#pragma once

#include <atomic>
#include <functional>
#include <string>

#include "logger.hpp"

namespace afx {

constexpr const char* kControlSocketPath = "/data/adb/afx.socket";

void controlServerLoop(const std::string& socketPath,
                       std::function<std::string()> statusProvider,
                       const std::atomic<bool>& stop,
                       Logger& logger);
int runControlClient(const std::string& socketPath, bool watch);

}
