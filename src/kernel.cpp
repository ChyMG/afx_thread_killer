#include "kernel.hpp"

#include "config.hpp"
#include "logger.hpp"
#include "status.hpp"
#include "util.hpp"
#include "../common/afx_auth.h"

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/sysmacros.h>
#include <sys/utsname.h>
#include <thread>
#include <unistd.h>

namespace afx {
namespace {

constexpr const char* kKillerDevice = "/dev/afx-killer";
constexpr const char* kCtlDevice = "/dev/afx_ctl";

bool waitForPath(const std::string& path, int timeoutMs)
{
    using Clock = std::chrono::steady_clock;
    const Clock::time_point deadline = Clock::now() + std::chrono::milliseconds(timeoutMs);
    while (Clock::now() < deadline) {
        if (fileExists(path)) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return fileExists(path);
}

std::string detectKmi()
{
    utsname info{};
    if (uname(&info) != 0) {
        return "6.6-android15";
    }

    const std::string release = info.release;
    int major = 0;
    int minor = 0;
    if (std::sscanf(release.c_str(), "%d.%d", &major, &minor) != 2) {
        return "6.6-android15";
    }

    int android = 0;
    const size_t position = release.find("android");
    if (position != std::string::npos) {
        android = std::atoi(release.c_str() + position + 7);
    }

    if (major == 5 && minor == 10) {
        return android >= 13 ? "5.10-android13" : "5.10-android12";
    }
    if (major == 5 && minor == 15) {
        return android >= 14 ? "5.15-android14" : "5.15-android13";
    }
    if (major == 6 && minor == 1) {
        return "6.1-android14";
    }
    if (major == 6 && minor == 6) {
        return "6.6-android15";
    }
    if (major == 6 && minor == 12) {
        return "6.12-android16";
    }
    if (major == 6 && minor >= 18) {
        return "6.18-android17";
    }
    return "unsupported";
}

bool loadWithFinitModule(const std::string& path, std::string& error)
{
    const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        error = path + ": " + std::strerror(errno);
        return false;
    }

#ifdef __NR_finit_module
    const long result = syscall(__NR_finit_module, fd, "", 0);
#else
    const long result = -1;
    errno = ENOSYS;
#endif
    const int savedErrno = errno;
    close(fd);

    if (result != 0) {
        error = path + ": " + std::strerror(savedErrno);
        return false;
    }
    return true;
}


std::string quoteShell(const std::string& value)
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

bool runModuleTool(const std::string& tool, const std::string& path, std::string& error)
{
    if (access(tool.c_str(), X_OK) != 0) {
        return false;
    }
    const std::string command = quoteShell(tool) + " " + quoteShell(path) + " 2>&1";
    FILE* pipe = popen(command.c_str(), "r");
    if (pipe == nullptr) {
        error = "popen " + tool + " failed";
        return false;
    }
    std::string output;
    char buffer[512];
    while (std::fgets(buffer, sizeof(buffer), pipe) != nullptr) {
        output += buffer;
    }
    const int status = pclose(pipe);
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0) {
        return true;
    }
    error = trim(output);
    if (error.empty()) {
        error = tool + " failed";
    }
    return false;
}

bool loadKoModule(const std::string& moduleDir, const std::string& path, std::string& error)
{
    const std::string insmod = moduleDir + "/sbin/insmod";
    if (runModuleTool(insmod, path, error)) {
        return true;
    }
    const std::string modprobe = moduleDir + "/sbin/modprobe";
    if (runModuleTool(modprobe, path, error)) {
        return true;
    }
    if (access(insmod.c_str(), X_OK) == 0 || access(modprobe.c_str(), X_OK) == 0) {
        return false;
    }
    return loadWithFinitModule(path, error);
}

void removeDeviceNodes()
{
    unlink(kKillerDevice);
    unlink(kCtlDevice);
}

std::string deviceSysfsPath(const char* name)
{
    return std::string("/sys/class/afx_killer/") + name + "/dev";
}

bool recreateDeviceNode(const std::string& nodePath, const std::string& sysfsPath)
{
    std::string content;
    if (!readFile(sysfsPath, content)) {
        unlink(nodePath.c_str());
        return false;
    }
    unsigned int majorNumber = 0;
    unsigned int minorNumber = 0;
    if (std::sscanf(trim(content).c_str(), "%u:%u", &majorNumber, &minorNumber) != 2) {
        unlink(nodePath.c_str());
        return false;
    }
    unlink(nodePath.c_str());
    if (mknod(nodePath.c_str(), S_IFCHR | 0600, makedev(majorNumber, minorNumber)) != 0) {
        return false;
    }
    chmod(nodePath.c_str(), 0600);
    chown(nodePath.c_str(), 0, 0);
    return true;
}

void resetDeviceNodes(Logger& logger)
{
    const std::string killerSys = deviceSysfsPath("afx-killer");
    const std::string ctlSys = deviceSysfsPath("afx_ctl");
    const bool killerOk = recreateDeviceNode(kKillerDevice, killerSys);
    const bool ctlOk = recreateDeviceNode(kCtlDevice, ctlSys);
    logger.warn("设备节点已销毁并尝试重建: killer=" + std::string(killerOk ? "ok" : "missing") +
                    " ctl=" + std::string(ctlOk ? "ok" : "missing"),
                "device nodes reset: killer=" + std::string(killerOk ? "ok" : "missing") +
                    " ctl=" + std::string(ctlOk ? "ok" : "missing"));
}

void fixDevicePermissions()
{
    const char* paths[] = {kKillerDevice, kCtlDevice};
    for (const char* path : paths) {
        if (fileExists(path)) {
            chmod(path, 0600);
            chown(path, 0, 0);
        }
    }
}

}

std::string KernelController::currentKmi()
{
    return detectKmi();
}

bool KernelController::koAvailableForCurrentKmi(const std::string& moduleDir)
{
    const std::string kmi = detectKmi();
    if (kmi == "unsupported") {
        return false;
    }
    return fileExists(moduleDir + "/lib/modules/afx_killer_" + kmi + ".ko");
}

KernelController::~KernelController()
{
    close();
}

void KernelController::close()
{
    if (killerFd_ >= 0) {
        ::close(killerFd_);
        killerFd_ = -1;
    }
}

bool KernelController::initializeKpm(const std::string& moduleDir, Logger& logger, std::string& error)
{
    unlink(kKillerDevice);
    unlink(kCtlDevice);

    if (!detectKpmSupport()) {
        error = "Ksud KPM support unavailable";
        return false;
    }

    const std::string kpmPath = moduleDir + "/kpm/afx_killer.kpm";
    if (!loadKpmModule(kpmPath, error)) {
        return false;
    }

    std::string output;
    const std::string authArgs = "auth " + std::to_string(static_cast<long>(getpid()));
    if (!controlKpm(authArgs, output)) {
        error = trim(output);
        if (error.empty()) {
            error = "ksud kpm control auth failed";
        }
        return false;
    }

    kpmBackend_ = true;
    killerFd_ = -1;
    logger.info("KPM 后端已就绪", "KPM backend ready");
    return true;
}

bool KernelController::initialize(const std::string& moduleDir, Logger& logger,
                                  bool allowModuleLoad, int waitTimeoutMs, std::string& error)
{
    if (!fileExists(kKillerDevice)) {
        if (!allowModuleLoad) {
            if (!waitForPath(kKillerDevice, waitTimeoutMs)) {
                error = "timed out waiting for /dev/afx-killer";
                return false;
            }
        } else if (!loadModule(moduleDir, logger, error)) {
            if (!fileExists(kKillerDevice) && !fileExists(deviceSysfsPath("afx-killer"))) {
                return false;
            }
            logger.warn("KO 加载失败但设备节点已出现，销毁并重建节点",
                        "KO load failed but device node appeared; resetting nodes");
            resetDeviceNodes(logger);
        }
    } else {
        logger.info("内核设备已存在", "kernel device already present");
    }

    if (!waitForPath(kKillerDevice, waitTimeoutMs)) {
        error = "/dev/afx-killer did not appear";
        return false;
    }

    fixDevicePermissions();

    if (!handshake(logger, error)) {
        logger.warn("握手失败，清理遗留设备节点", "handshake failed; clearing leftover device nodes");
        removeDeviceNodes();
        return false;
    }

    fixDevicePermissions();
    return openKiller(error);
}

bool KernelController::loadModule(const std::string& moduleDir, Logger& logger, std::string& error)
{
    const std::string kmi = detectKmi();
    const std::string koDir = moduleDir + "/lib/modules";
    const std::string path = koDir + "/afx_killer_" + kmi + ".ko";

    if (kmi == "unsupported" || !fileExists(path)) {
        error = "no KO for KMI " + kmi;
        return false;
    }

    logger.info("正在加载内核模块: " + path + " (" + kmi + ")",
                "loading kernel module: " + path + " (" + kmi + ")");
    if (!loadKoModule(moduleDir, path, error)) {
        if (errno == EEXIST || error.find("File exists") != std::string::npos) {
            return true;
        }
        return false;
    }

    if (!waitForPath(kKillerDevice, 5000)) {
        error = "kernel module loaded but /dev/afx-killer is missing";
        return false;
    }
    return true;
}

bool KernelController::handshake(Logger& logger, std::string& error)
{
    if (!waitForPath(kCtlDevice, 5000)) {
        if (fileExists(kKillerDevice)) {
            error = "kernel module is already authenticated and /dev/afx_ctl is gone";
        } else {
            error = "/dev/afx_ctl did not appear";
        }
        return false;
    }

    fixDevicePermissions();

    const int fd = open(kCtlDevice, O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        error = std::string(kCtlDevice) + ": " + std::strerror(errno);
        return false;
    }

    char challenge[128] = {};
    ssize_t readSize = 0;
    for (int attempt = 0; attempt < 20 && readSize < 64; ++attempt) {
        const ssize_t current = read(fd, challenge + readSize, sizeof(challenge) - 1 - readSize);
        if (current > 0) {
            readSize += current;
            continue;
        }
        if (current < 0 && errno == EINTR) {
            continue;
        }
        break;
    }
    if (readSize < 64) {
        ::close(fd);
        error = "failed to read handshake challenge";
        return false;
    }

    uint8_t nonce[32] = {};
    if (afx_auth_hex_to_bytes(challenge, nonce, sizeof(nonce)) != 0) {
        ::close(fd);
        error = "invalid handshake challenge";
        return false;
    }

    const uint32_t pid = static_cast<uint32_t>(getpid());
    char response[65] = {};
    afx_auth_response(nonce, pid, response);

    char payload[128] = {};
    const int length = std::snprintf(payload, sizeof(payload), "%u %s\n", pid, response);
    if (length <= 0) {
        ::close(fd);
        error = "failed to build handshake payload";
        return false;
    }

    size_t offset = 0;
    while (offset < static_cast<size_t>(length)) {
        const ssize_t written = write(fd, payload + offset, static_cast<size_t>(length) - offset);
        if (written > 0) {
            offset += static_cast<size_t>(written);
            continue;
        }
        if (written < 0 && errno == EINTR) {
            continue;
        }
        error = std::string("handshake write failed: ") + std::strerror(errno);
        ::close(fd);
        return false;
    }
    ::close(fd);

    logger.info("内核握手成功", "kernel handshake succeeded");
    return true;
}

bool KernelController::openKiller(std::string& error)
{
    if (!waitForPath(kKillerDevice, 3000)) {
        error = "/dev/afx-killer is missing";
        return false;
    }
    killerFd_ = open(kKillerDevice, O_WRONLY | O_CLOEXEC);
    if (killerFd_ < 0) {
        error = std::string(kKillerDevice) + ": " + std::strerror(errno);
        return false;
    }
    return true;
}

bool KernelController::submit(pid_t pid, bool enforcing, int signalNumber, std::string& error)
{
    if (kpmBackend_) {
        char args[128] = {};
        const int length = std::snprintf(args, sizeof(args), "%ld %s -%d",
                                         static_cast<long>(pid),
                                         modeName(enforcing).c_str(),
                                         signalNumber);
        if (length <= 0) {
            error = "failed to build KPM kill request";
            return false;
        }
        std::string output;
        if (!controlKpm(args, output)) {
            error = trim(output);
            if (error.empty()) {
                error = "ksud kpm control failed";
            }
            return false;
        }
        return true;
    }

    if (killerFd_ < 0) {
        if (!openKiller(error)) {
            return false;
        }
    }

    char payload[128] = {};
    const int length = std::snprintf(payload, sizeof(payload), "%ld %s -%d\n",
                                     static_cast<long>(pid),
                                     modeName(enforcing).c_str(),
                                     signalNumber);
    if (length <= 0) {
        error = "failed to build kill request";
        return false;
    }

    size_t offset = 0;
    while (offset < static_cast<size_t>(length)) {
        const ssize_t written = write(killerFd_, payload + offset,
                                      static_cast<size_t>(length) - offset);
        if (written > 0) {
            offset += static_cast<size_t>(written);
            continue;
        }
        if (written < 0 && errno == EINTR) {
            continue;
        }
        error = std::string("device write failed: ") + std::strerror(errno);
        close();
        return false;
    }
    return true;
}

}
