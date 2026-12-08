#include "status.hpp"

#include "config.hpp"
#include "util.hpp"

#include <cerrno>
#include <fcntl.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>
#include <zlib.h>

namespace afx {
namespace {

constexpr const char* kKsudPath = "/data/adb/ksud";
constexpr const char* kModuleId = "afx_thread_killer";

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


std::string buildDaemonStatus(const std::string& moduleDir, const std::string& backend,
                              const std::string& kmi, bool enforcing, int threads,
                              bool koLoaded, bool kpmLoaded, int kernelThreads, int userThreads)
{
    std::string moduleVersion;
    std::string moduleProp;
    if (readFile(moduleDir + "/module.prop", moduleProp)) {
        size_t position = 0;
        while (position <= moduleProp.size()) {
            const size_t end = moduleProp.find('\n', position);
            const std::string line = moduleProp.substr(
                position, end == std::string::npos ? std::string::npos : end - position);
            if (line.rfind("version=", 0) == 0) {
                moduleVersion = trim(line.substr(8));
                break;
            }
            if (end == std::string::npos) {
                break;
            }
            position = end + 1;
        }
    }
    std::string kpmVersion;
    readFile(moduleDir + "/kpm/version", kpmVersion);
    kpmVersion = trim(kpmVersion);

    std::string kernelVersion;
    utsname info{};
    if (uname(&info) == 0) {
        kernelVersion = info.release;
    }

    return "INSTALLED=1\n" +
        std::string("PID=") + std::to_string(static_cast<long>(getpid())) + "\n" +
        "STATUS=RUNNING\n" +
        "MODDIR=" + moduleDir + "\n" +
        "BACKEND=" + backend + "\n" +
        "KMI=" + kmi + "\n" +
        "MODE=" + modeName(enforcing) + "\n" +
        std::string("ENFORCING=") + (enforcing ? "1" : "0") + "\n" +
        std::string("THREADS=") + std::to_string(threads) + "\n" +
        std::string("KTHREADS=") + std::to_string(kernelThreads) + "\n" +
        std::string("UTHREADS=") + std::to_string(userThreads) + "\n" +
        std::string("KTHREAD=") + (kernelThreads > 0 ? "1" : "0") + "\n" +
        std::string("USER_THREADS=") + (userThreads > 0 ? "1" : "0") + "\n" +
        std::string("KO_LOADED=") + (koLoaded ? "1" : "0") + "\n" +
        std::string("KPM_LOADED=") + (kpmLoaded ? "1" : "0") + "\n" +
        "MODVERSION=" + moduleVersion + "\n" +
        "KPM_VERSION=" + kpmVersion + "\n" +
        "KERNEL=" + kernelVersion + "\n";
}

bool writeDaemonStatus(const std::string& moduleDir, const std::string& backend,
                       const std::string& kmi, bool enforcing, int threads,
                       bool koLoaded, bool kpmLoaded, int kernelThreads, int userThreads)
{
    if (moduleDir.empty()) {
        return false;
    }
    const std::string content =
        buildDaemonStatus(moduleDir, backend, kmi, enforcing, threads,
                          koLoaded, kpmLoaded, kernelThreads, userThreads);
    const std::string path = moduleDir + "/status";
    const std::string temp = path + ".tmp";
    const int fd = open(temp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) {
        return false;
    }
    size_t offset = 0;
    bool ok = true;
    while (offset < content.size()) {
        const ssize_t written = write(fd, content.data() + offset, content.size() - offset);
        if (written > 0) {
            offset += static_cast<size_t>(written);
            continue;
        }
        if (written < 0 && errno == EINTR) {
            continue;
        }
        ok = false;
        break;
    }
    close(fd);
    if (!ok) {
        unlink(temp.c_str());
        return false;
    }
    if (rename(temp.c_str(), path.c_str()) != 0) {
        unlink(temp.c_str());
        return false;
    }
    return true;
}

}
