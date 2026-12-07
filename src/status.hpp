#pragma once

#include <string>

namespace afx {

enum class RootManager {
    Unknown,
    Magisk,
    KernelSU,
    APatch,
};

RootManager detectRootManager();
std::string rootManagerName(RootManager manager);
bool detectKpmSupport();
bool moduleSignatureEnforced();
bool kpmFilePresent(const std::string& moduleDir);
bool kpmLoaded();
bool loadKpmModule(const std::string& kpmPath, std::string& error);
bool controlKpm(const std::string& args, std::string& output);
bool updateModuleStatus(const std::string& description);

}
