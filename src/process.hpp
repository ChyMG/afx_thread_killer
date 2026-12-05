#pragma once

#include <string>
#include <sys/types.h>
#include <vector>

namespace afx {

struct ProcessInfo {
    pid_t pid = 0;
    std::string name;
};

bool readProcessName(pid_t pid, std::string& name);
std::vector<ProcessInfo> listProcesses(unsigned shardIndex, unsigned shardCount);
bool processMatchesEntry(const std::string& processName, const std::string& entry);
bool processMatchesAny(const std::string& processName, const std::vector<std::string>& entries);
bool readProcessStatus(pid_t pid, pid_t& parentPid, int& uid, std::string& comm);
bool readOomScoreAdj(pid_t pid, int& value);
bool isZygoteProcess(pid_t pid, int uid, const std::string& processName);

}
