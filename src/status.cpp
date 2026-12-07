#include "status.hpp"

#include "util.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>
#include <zlib.h>

namespace afx {
namespace {

constexpr const char* kKsudPath = "/data/adb/ksud";
constexpr const char* kModuleId = "afx_thread_killer";

bool pathExists(const char* path)
{
    struct stat info {};
    return stat(path, &info) == 0;
}

bool pathExecutable(const char* path)
{
    return access(path, X_OK) == 0;
}

}

RootManager detectRootManager()
{
    if (pathExecutable("/data/adb/ksud") || pathExists("/data/adb/ksu")) {
        return RootManager::KernelSU;
    }
    if (pathExists("/data/adb/apd") || pathExists("/data/adb/ap/bin/apd") ||
        pathExecutable("/data/adb/kpatch")) {
        return RootManager::APatch;
    }
    if (pathExists("/data/adb/magisk") || pathExecutable("/data/adb/magisk/magisk64") ||
        pathExecutable("/data/adb/magisk/magisk")) {
        return RootManager::Magisk;
    }
    return RootManager::Unknown;
}

std::string rootManagerName(RootManager manager)
{
    switch (manager) {
    case RootManager::KernelSU:
        return "KernelSU";
    case RootManager::APatch:
        return "APatch";
    case RootManager::Magisk:
        return "Magisk";
    case RootManager::Unknown:
    default:
        return "Unknown";
    }
}


std::string shellQuote(const std::string& value)
{
    std::string result = "'";
    for (char ch : value) {
        if (ch == '\'') {
            result += "'\\''";
        } else {
            result.push_back(ch);
        }
    }
    result.push_back('\'');
    return result;
}

bool runKsudCommand(const std::string& command, std::string& output)
{
    FILE* pipe = popen(command.c_str(), "r");
    if (pipe == nullptr) {
        return false;
    }
    output.clear();
    char buffer[512];
    while (std::fgets(buffer, sizeof(buffer), pipe) != nullptr) {
        output += buffer;
    }
    const int status = pclose(pipe);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool moduleSignatureEnforced()
{
    std::string value;
    if (readFile("/sys/module/module/parameters/sig_enforce", value)) {
        const std::string cleaned = toLower(trim(value));
        if (cleaned == "y" || cleaned == "1" || cleaned == "true") {
            return true;
        }
        if (cleaned == "n" || cleaned == "0" || cleaned == "false") {
            return false;
        }
    }

    gzFile config = gzopen("/proc/config.gz", "rb");
    if (config == nullptr) {
        return false;
    }
    char line[256];
    bool enforced = false;
    while (gzgets(config, line, sizeof(line)) != nullptr) {
        if (trim(line) == "CONFIG_MODULE_SIG_FORCE=y") {
            enforced = true;
            break;
        }
    }
    gzclose(config);
    return enforced;
}

bool detectKpmSupport()
{
    if (detectRootManager() != RootManager::KernelSU) {
        return false;
    }
    if (access(kKsudPath, X_OK) != 0) {
        return false;
    }

    FILE* pipe = popen("/data/adb/ksud kpm version 2>/dev/null", "r");
    if (pipe == nullptr) {
        return false;
    }

    char buffer[256];
    bool hasOutput = false;
    while (std::fgets(buffer, sizeof(buffer), pipe) != nullptr) {
        if (!trim(buffer).empty()) {
            hasOutput = true;
        }
    }

    const int status = pclose(pipe);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        return false;
    }
    return hasOutput;
}

bool kpmFilePresent(const std::string& moduleDir)
{
    return fileExists(moduleDir + "/kpm/afx_killer.kpm");
}

bool kpmLoaded()
{
    if (access(kKsudPath, X_OK) != 0) {
        return false;
    }
    std::string output;
    if (!runKsudCommand("/data/adb/ksud kpm list 2>/dev/null", output)) {
        return false;
    }
    return output.find("afx_killer") != std::string::npos;
}

bool controlKpm(const std::string& args, std::string& output)
{
    if (access(kKsudPath, X_OK) != 0) {
        output = "ksud not found";
        return false;
    }
    const std::string command = "/data/adb/ksud kpm control afx_killer " + shellQuote(args) + " 2>&1";
    return runKsudCommand(command, output);
}

bool loadKpmModule(const std::string& kpmPath, std::string& error)
{
    if (!fileExists(kpmPath)) {
        error = "KPM file missing: " + kpmPath;
        return false;
    }
    if (kpmLoaded()) {
        return true;
    }

    std::string output;
    const std::string command = "/data/adb/ksud kpm load " + shellQuote(kpmPath) + " 2>&1";
    if (!runKsudCommand(command, output)) {
        error = trim(output);
        if (error.empty()) {
            error = "ksud kpm load failed";
        }
        return false;
    }
    return true;
}

bool updateModuleStatus(const std::string& description)
{
    if (description.empty() || access(kKsudPath, X_OK) != 0) {
        return false;
    }

    std::vector<std::string> environment;
    for (char** item = environ; item != nullptr && *item != nullptr; ++item) {
        const std::string entry(*item);
        if (entry.rfind("KSU_MODULE=", 0) == 0 || entry.rfind("KSU=", 0) == 0) {
            continue;
        }
        environment.push_back(entry);
    }
    environment.push_back(std::string("KSU_MODULE=") + kModuleId);
    environment.push_back("KSU=true");

    std::vector<char*> envp;
    envp.reserve(environment.size() + 1);
    for (std::string& entry : environment) {
        envp.push_back(const_cast<char*>(entry.c_str()));
    }
    envp.push_back(nullptr);

    char* argv[] = {
        const_cast<char*>("ksud"),
        const_cast<char*>("module"),
        const_cast<char*>("config"),
        const_cast<char*>("set"),
        const_cast<char*>("override.description"),
        const_cast<char*>(description.c_str()),
        nullptr,
    };

    const pid_t pid = fork();
    if (pid < 0) {
        return false;
    }
    if (pid == 0) {
        execve(kKsudPath, argv, envp.data());
        _exit(127);
    }

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            return false;
        }
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

}
