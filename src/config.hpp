#pragma once

#include <string>
#include <vector>

namespace afx {

struct Config {
    std::vector<std::string> zygoteKills;
    std::vector<std::string> nativeKills;
    std::vector<std::string> excludes;
    bool enforcing = true;
    int signalNumber = 9;
    bool lowMemMode = true;
    bool customMode = false;
    int customIntervalMs = 500;
    int threads = 2;
    std::string logFile = "/sdcard/AFX/AFXThreadKiller.log";
    std::string pidFile = "/sdcard/AFX/AFXThreadKiller.pid";
    int pollIntervalMs = 200;
    std::string sourcePath;
};

struct ConfigLoadResult {
    bool ok = false;
    std::string error;
    std::vector<std::string> warnings;
};

ConfigLoadResult loadConfig(const std::string& path, Config& config);
std::string findDefaultConfig();
std::string signalName(int signalNumber);
std::string modeName(bool enforcing);

}
