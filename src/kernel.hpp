#pragma once

#include <string>
#include <sys/types.h>

namespace afx {

class Logger;

class KernelController {
public:
    KernelController() = default;
    ~KernelController();

    KernelController(const KernelController&) = delete;
    KernelController& operator=(const KernelController&) = delete;

    bool initialize(const std::string& moduleDir, Logger& logger, bool allowModuleLoad,
                    int waitTimeoutMs, std::string& error);
    bool initializeKpm(const std::string& moduleDir, Logger& logger, std::string& error);
    static std::string currentKmi();
    static bool koAvailableForCurrentKmi(const std::string& moduleDir);
    bool submit(pid_t pid, bool enforcing, int signalNumber, std::string& error);
    void close();

private:
    bool loadModule(const std::string& moduleDir, Logger& logger, std::string& error);
    bool handshake(Logger& logger, std::string& error);
    bool openKiller(std::string& error);

    int killerFd_ = -1;
    bool kpmBackend_ = false;
};

}
