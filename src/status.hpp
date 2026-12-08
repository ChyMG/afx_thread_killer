#pragma once

#include <string>

namespace afx {

bool detectKpmSupport();
bool moduleSignatureEnforced();
bool kpmFilePresent(const std::string& moduleDir);
bool kpmLoaded();
bool loadKpmModule(const std::string& kpmPath, std::string& error);
bool controlKpm(const std::string& args, std::string& output);
bool updateModuleStatus(const std::string& description);
bool writeDaemonStatus(const std::string& moduleDir, const std::string& backend,
                       const std::string& kmi, bool enforcing, int threads,
                       bool koLoaded, bool kpmLoaded, bool kernelThread, bool userThreads);

}
