#include "process.hpp"

#include "util.hpp"

#include <sstream>

#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <utility>

namespace afx {

bool readProcessName(pid_t pid, std::string& name)
{
    char path[64] = {};
    std::snprintf(path, sizeof(path), "/proc/%ld/cmdline", static_cast<long>(pid));

    const int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }

    char buffer[2048] = {};
    const ssize_t readSize = read(fd, buffer, sizeof(buffer) - 1);
    close(fd);

    if (readSize <= 0) {
        return false;
    }

    size_t length = 0;
    while (length < static_cast<size_t>(readSize) && buffer[length] != '\0') {
        ++length;
    }
    if (length == 0) {
        return false;
    }

    name.assign(buffer, length);
    return true;
}

std::vector<ProcessInfo> listProcesses(unsigned shardIndex, unsigned shardCount)
{
    std::vector<ProcessInfo> result;
    if (shardCount == 0) {
        shardCount = 1;
    }
    if (shardIndex >= shardCount) {
        return result;
    }

    DIR* directory = opendir("/proc");
    if (directory == nullptr) {
        return result;
    }

    while (dirent* entry = readdir(directory)) {
        if (!allDigits(entry->d_name)) {
            continue;
        }

        errno = 0;
        char* end = nullptr;
        const long parsed = std::strtol(entry->d_name, &end, 10);
        if (errno != 0 || end == nullptr || *end != '\0' || parsed <= 1 || parsed > INT_MAX) {
            continue;
        }

        const pid_t pid = static_cast<pid_t>(parsed);
        if (pid == getpid()) {
            continue;
        }
        if (shardCount > 1 &&
            (static_cast<unsigned long>(pid) % shardCount) != static_cast<unsigned long>(shardIndex)) {
            continue;
        }

        std::string name;
        if (readProcessName(pid, name)) {
            result.push_back(ProcessInfo{pid, std::move(name)});
        }
    }

    closedir(directory);
    return result;
}

bool processMatchesEntry(const std::string& processName, const std::string& entry)
{
    if (entry.empty()) {
        return false;
    }
    if (processName == entry) {
        return true;
    }

    const size_t processSlash = processName.find_last_of('/');
    if (processSlash != std::string::npos &&
        processName.compare(processSlash + 1, std::string::npos, entry) == 0) {
        return true;
    }

    const size_t entrySlash = entry.find_last_of('/');
    if (entrySlash != std::string::npos &&
        entry.compare(entrySlash + 1, std::string::npos, processName) == 0) {
        return true;
    }

    return processName.size() > entry.size() &&
           processName.compare(0, entry.size(), entry) == 0 &&
           processName[entry.size()] == ':';
}

bool processMatchesAny(const std::string& processName, const std::vector<std::string>& entries)
{
    for (const std::string& entry : entries) {
        if (processMatchesEntry(processName, entry)) {
            return true;
        }
    }
    return false;
}


bool readProcessStatus(pid_t pid, pid_t& parentPid, int& uid, std::string& comm)
{
    char path[64] = {};
    std::snprintf(path, sizeof(path), "/proc/%ld/status", static_cast<long>(pid));
    std::string content;
    if (!readFile(path, content)) {
        return false;
    }

    parentPid = -1;
    uid = -1;
    comm.clear();

    std::istringstream input(content);
    std::string line;
    while (std::getline(input, line)) {
        if (line.rfind("Name:", 0) == 0) {
            comm = trim(line.substr(5));
        } else if (line.rfind("PPid:", 0) == 0) {
            parentPid = static_cast<pid_t>(std::strtol(trim(line.substr(5)).c_str(), nullptr, 10));
        } else if (line.rfind("Uid:", 0) == 0) {
            std::istringstream values(trim(line.substr(4)));
            long primary = 0;
            if (values >> primary) {
                uid = static_cast<int>(primary);
            }
        }
    }
    return !comm.empty();
}

bool readOomScoreAdj(pid_t pid, int& value)
{
    char path[64] = {};
    std::snprintf(path, sizeof(path), "/proc/%ld/oom_score_adj", static_cast<long>(pid));
    std::string content;
    if (!readFile(path, content)) {
        return false;
    }
    const std::string cleaned = trim(content);
    if (cleaned.empty()) {
        return false;
    }
    errno = 0;
    char* end = nullptr;
    const long parsed = std::strtol(cleaned.c_str(), &end, 10);
    if (errno != 0 || end == nullptr || *end != '\0') {
        return false;
    }
    value = static_cast<int>(parsed);
    return true;
}

bool isZygoteProcess(pid_t pid, int uid, const std::string& processName)
{
    if (uid >= 10000 && processName.find('.') != std::string::npos) {
        return true;
    }

    pid_t current = pid;
    for (int depth = 0; depth < 32; ++depth) {
        pid_t parent = -1;
        int currentUid = -1;
        std::string comm;
        if (!readProcessStatus(current, parent, currentUid, comm)) {
            return false;
        }
        if (comm == "zygote" || comm == "zygote64" || comm == "usap32" || comm == "usap64") {
            return true;
        }
        if (current <= 1 || parent <= 1 || parent == current) {
            break;
        }
        current = parent;
    }
    return false;
}

}
