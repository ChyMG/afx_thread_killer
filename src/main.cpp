#include "config.hpp"
#include "control.hpp"
#include "foreground.hpp"
#include "kernel.hpp"
#include "logger.hpp"
#include "process.hpp"
#include "status.hpp"
#include "util.hpp"

#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <exception>
#include <fcntl.h>
#include <functional>
#include <iostream>
#include <mutex>
#include <poll.h>
#include <pthread.h>
#include <string>
#include <sys/eventfd.h>
#include <sys/prctl.h>
#include <sys/signalfd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#ifndef AFX_GIT_HASH
#define AFX_GIT_HASH "unknown"
#endif

namespace afx {
namespace {

constexpr int kStartupGraceMs = 800;
constexpr int kSubmitCooldownMs = 500;
constexpr int kForceStopCooldownMs = 3000;

struct SharedState {
    std::mutex mutex;
    std::condition_variable wake;
    uint64_t generation = 0;
    std::vector<std::string> zygoteTargets;
    std::vector<std::string> nativeTargets;
    std::vector<std::string> excludes;
    bool enforcing = true;
    std::atomic<bool> stop{false};
};

struct StateSnapshot {
    std::vector<std::string> zygoteTargets;
    std::vector<std::string> nativeTargets;
    std::vector<std::string> excludes;
    bool enforcing = true;
    uint64_t generation = 0;
};

struct KillRequest {
    pid_t pid = 0;
    std::string name;
    bool zygote = false;
};

class KillQueue {
public:
    explicit KillQueue(int wakeFd)
        : wakeFd_(wakeFd)
    {
    }

    void push(pid_t pid, const std::string& name, bool zygote)
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (!queued_.insert(pid).second) {
                return;
            }
            requests_.push_back(KillRequest{pid, name, zygote});
        }
        const uint64_t one = 1;
        while (write(wakeFd_, &one, sizeof(one)) < 0 && errno == EINTR) {
        }
    }

    std::vector<KillRequest> drain()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<KillRequest> output(requests_.begin(), requests_.end());
        requests_.clear();
        queued_.clear();
        return output;
    }

private:
    int wakeFd_ = -1;
    std::mutex mutex_;
    std::unordered_set<pid_t> queued_;
    std::deque<KillRequest> requests_;
};

class ForceStopQueue {
public:
    void push(const std::string& package)
    {
        if (package.empty()) {
            return;
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (!queued_.insert(package).second) {
                return;
            }
            requests_.push_back(package);
        }
        cond_.notify_one();
    }

    bool pop(std::string& package, const std::atomic<bool>& stop)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        cond_.wait_for(lock, std::chrono::milliseconds(100), [&] {
            return stop.load(std::memory_order_relaxed) || !requests_.empty();
        });
        if (requests_.empty()) {
            return false;
        }
        package = std::move(requests_.front());
        requests_.pop_front();
        queued_.erase(package);
        return true;
    }

private:
    std::mutex mutex_;
    std::condition_variable cond_;
    std::deque<std::string> requests_;
    std::unordered_set<std::string> queued_;
};

StateSnapshot takeSnapshot(SharedState& state)
{
    std::lock_guard<std::mutex> lock(state.mutex);
    StateSnapshot snapshot;
    snapshot.zygoteTargets = state.zygoteTargets;
    snapshot.nativeTargets = state.nativeTargets;
    snapshot.excludes = state.excludes;
    snapshot.enforcing = state.enforcing;
    snapshot.generation = state.generation;
    return snapshot;
}

void requestStop(SharedState& state)
{
    state.stop.store(true, std::memory_order_relaxed);
    state.wake.notify_all();
}

void sleepInterruptible(int milliseconds, const std::atomic<bool>& stop)
{
    using Clock = std::chrono::steady_clock;
    const Clock::time_point deadline = Clock::now() + std::chrono::milliseconds(milliseconds);
    while (!stop.load(std::memory_order_relaxed)) {
        const Clock::time_point now = Clock::now();
        if (now >= deadline) {
            break;
        }
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now);
        const int sleepMs = remaining.count() > 50 ? 50 : static_cast<int>(remaining.count());
        if (sleepMs <= 0) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(sleepMs));
    }
}

bool setOomScoreAdj(const std::string& value, std::string& error)
{
    const int fd = open("/proc/self/oom_score_adj", O_WRONLY | O_CLOEXEC);
    if (fd < 0) {
        error = std::string("open failed: ") + std::strerror(errno);
        return false;
    }

    const std::string data = value + "\n";
    const ssize_t written = write(fd, data.data(), data.size());
    const int savedErrno = errno;
    close(fd);

    if (written != static_cast<ssize_t>(data.size())) {
        error = std::string("write failed: ") + std::strerror(savedErrno);
        return false;
    }
    return true;
}

std::string joinList(const std::vector<std::string>& values, const std::string& separator)
{
    std::string result;
    for (size_t i = 0; i < values.size(); ++i) {
        if (i != 0) {
            result += separator;
        }
        result += values[i];
    }
    return result;
}

bool targetExcluded(const std::string& target, const std::vector<std::string>& excludes)
{
    for (const std::string& exclusion : excludes) {
        if (processMatchesEntry(target, exclusion)) {
            return true;
        }
    }
    return false;
}

bool forceStopPackage(const std::string& package, std::string& error)
{
    if (package.empty()) {
        error = "empty package";
        return false;
    }

    const pid_t child = fork();
    if (child < 0) {
        error = std::string("fork failed: ") + std::strerror(errno);
        return false;
    }
    if (child == 0) {
        execl("/system/bin/cmd", "cmd", "activity", "force-stop", package.c_str(),
              static_cast<char*>(nullptr));
        execl("/system/bin/am", "am", "force-stop", package.c_str(),
              static_cast<char*>(nullptr));
        _exit(127);
    }

    int status = 0;
    bool finished = false;
    for (int attempt = 0; attempt < 50; ++attempt) {
        const pid_t result = waitpid(child, &status, WNOHANG);
        if (result == child) {
            finished = true;
            break;
        }
        if (result < 0 && errno != EINTR) {
            error = std::string("waitpid failed: ") + std::strerror(errno);
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    if (!finished) {
        kill(child, SIGKILL);
        waitpid(child, &status, 0);
        error = "force-stop timeout";
        return false;
    }
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0) {
        return true;
    }
    if (WIFEXITED(status)) {
        error = "force-stop exit " + std::to_string(WEXITSTATUS(status));
    } else {
        error = "force-stop terminated";
    }
    return false;
}

void computeActiveTargets(const Config& config, const std::vector<std::string>& foreground,
                          std::vector<std::string>& zygoteTargets,
                          std::vector<std::string>& nativeTargets)
{
    std::unordered_set<std::string> foregroundSet(foreground.begin(), foreground.end());
    zygoteTargets.clear();
    nativeTargets.clear();

    for (const std::string& target : config.zygoteKills) {
        if (target.empty() || targetExcluded(target, config.excludes)) {
            continue;
        }
        const std::string base = basePackage(target);
        if (foregroundSet.count(target) != 0 || foregroundSet.count(base) != 0) {
            continue;
        }
        zygoteTargets.push_back(target);
    }

    for (const std::string& target : config.nativeKills) {
        if (target.empty() || targetExcluded(target, config.excludes)) {
            continue;
        }
        nativeTargets.push_back(target);
    }
}

void applyActiveTargets(SharedState& state, Logger& logger, const Config& config,
                        const std::vector<std::string>& zygoteTargets,
                        const std::vector<std::string>& nativeTargets)
{
    std::vector<std::string> oldZygote;
    std::vector<std::string> oldNative;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        oldZygote = state.zygoteTargets;
        oldNative = state.nativeTargets;
        const bool oldEnforcing = state.enforcing;
        state.zygoteTargets = zygoteTargets;
        state.nativeTargets = nativeTargets;
        state.excludes = config.excludes;
        state.enforcing = config.enforcing;
        if (oldZygote != zygoteTargets || oldNative != nativeTargets ||
            oldEnforcing != config.enforcing) {
            ++state.generation;
        }
    }

    if (oldZygote == zygoteTargets && oldNative == nativeTargets) {
        return;
    }

    state.wake.notify_all();

    std::unordered_set<std::string> oldZygoteSet(oldZygote.begin(), oldZygote.end());
    std::unordered_set<std::string> oldNativeSet(oldNative.begin(), oldNative.end());
    std::unordered_set<std::string> newZygoteSet(zygoteTargets.begin(), zygoteTargets.end());
    std::unordered_set<std::string> newNativeSet(nativeTargets.begin(), nativeTargets.end());

    for (const std::string& target : zygoteTargets) {
        if (oldZygoteSet.count(target) == 0) {
            logger.info("ZyP 目标进入后台，已启用 force-stop: " + target,
                        "zygote target in background; force-stop enabled: " + target);
        }
    }
    for (const std::string& target : nativeTargets) {
        if (oldNativeSet.count(target) == 0) {
            logger.info("Native 目标已启用杀死: " + target,
                        "native target enabled for killing: " + target);
        }
    }
    for (const std::string& target : oldZygote) {
        if (newZygoteSet.count(target) == 0) {
            logger.info("ZyP 目标不再处于后台，暂停杀死: " + target,
                        "zygote target no longer background; killing paused: " + target);
        }
    }
    for (const std::string& target : oldNative) {
        if (newNativeSet.count(target) == 0) {
            logger.info("Native 目标暂停杀死: " + target,
                        "native target paused: " + target);
        }
    }
}

bool zygoteKillAllowed(pid_t pid, bool enforcing)
{
    int oomAdj = 0;
    if (!readOomScoreAdj(pid, oomAdj)) {
        return false;
    }
    if (enforcing) {
        return oomAdj > 0;
    }
    return oomAdj >= 900;
}

void scannerLoop(SharedState& state, KillQueue& queue, ForceStopQueue& forceStopQueue,
                 Logger& logger, int index, int count, int intervalMs)
{
    const std::string threadName = "[AFX/Scaner:" + std::to_string(index) + "]";
    prctl(PR_SET_NAME, threadName.c_str(), 0, 0, 0);
    logger.info(threadName + " 已启动", threadName + " started");

    std::unordered_map<pid_t, std::chrono::steady_clock::time_point> firstSeen;
    std::unordered_map<std::string, std::chrono::steady_clock::time_point> lastForceStop;

    while (!state.stop.load(std::memory_order_relaxed)) {
        try {
            const StateSnapshot snapshot = takeSnapshot(state);
            if (snapshot.zygoteTargets.empty() && snapshot.nativeTargets.empty()) {
                std::unique_lock<std::mutex> lock(state.mutex);
                state.wake.wait(lock, [&state, &snapshot] {
                    return state.stop.load(std::memory_order_relaxed) ||
                           state.generation != snapshot.generation;
                });
                continue;
            }

            const std::vector<ProcessInfo> processes =
                listProcesses(static_cast<unsigned>(index - 1), static_cast<unsigned>(count));
            const auto now = std::chrono::steady_clock::now();

            for (const ProcessInfo& process : processes) {
                if (state.stop.load(std::memory_order_relaxed)) {
                    break;
                }
                if (process.pid <= 2) {
                    continue;
                }

                const bool zygoteMatch = processMatchesAny(process.name, snapshot.zygoteTargets);
                const bool nativeMatch = processMatchesAny(process.name, snapshot.nativeTargets);
                if (!zygoteMatch && !nativeMatch) {
                    continue;
                }
                if (processMatchesAny(process.name, snapshot.excludes)) {
                    continue;
                }

                pid_t parent = -1;
                int uid = -1;
                std::string comm;
                if (!readProcessStatus(process.pid, parent, uid, comm)) {
                    continue;
                }
                (void)parent;
                (void)comm;

                const bool zygoteProcess = isZygoteProcess(process.pid, uid, process.name);
                if (zygoteMatch && zygoteProcess) {
                    auto it = firstSeen.find(process.pid);
                    if (it == firstSeen.end()) {
                        firstSeen.emplace(process.pid, now);
                        continue;
                    }
                    const auto age = std::chrono::duration_cast<std::chrono::milliseconds>(now - it->second);
                    if (age.count() < kStartupGraceMs) {
                        continue;
                    }
                    if (!zygoteKillAllowed(process.pid, snapshot.enforcing)) {
                        continue;
                    }
                    const std::string package = basePackage(process.name);
                    auto last = lastForceStop.find(package);
                    if (last != lastForceStop.end() &&
                        std::chrono::duration_cast<std::chrono::milliseconds>(now - last->second).count() <
                            kForceStopCooldownMs) {
                        continue;
                    }
                    lastForceStop[package] = now;
                    forceStopQueue.push(package);
                    logger.info("已提交强制停止: " + package,
                                "force-stop queued: " + package);
                    continue;
                }

                if (nativeMatch && !zygoteProcess) {
                    queue.push(process.pid, process.name, false);
                }
            }

            if (firstSeen.size() > 4096) {
                firstSeen.clear();
            }
            if (lastForceStop.size() > 1024) {
                lastForceStop.clear();
            }

            std::unique_lock<std::mutex> lock(state.mutex);
            state.wake.wait_for(lock, std::chrono::milliseconds(intervalMs), [&state, &snapshot] {
                return state.stop.load(std::memory_order_relaxed) ||
                       state.generation != snapshot.generation;
            });
        } catch (const std::exception& exception) {
            logger.error(threadName + " 异常: " + exception.what(),
                         threadName + " exception: " + exception.what());
            sleepInterruptible(1000, state.stop);
        } catch (...) {
            logger.error(threadName + " 未知异常", threadName + " unknown exception");
            sleepInterruptible(1000, state.stop);
        }
    }

    logger.info(threadName + " 已停止", threadName + " stopped");
}

bool daemonize(std::string& error)
{
    const pid_t pid = fork();
    if (pid < 0) {
        error = std::string("fork failed: ") + std::strerror(errno);
        return false;
    }
    if (pid > 0) {
        _exit(0);
    }

    if (setsid() < 0) {
        error = std::string("setsid failed: ") + std::strerror(errno);
        return false;
    }

    umask(027);

    if (chdir("/") != 0) {
        error = std::string("chdir failed: ") + std::strerror(errno);
        return false;
    }

    const int devNull = open("/dev/null", O_RDWR);
    if (devNull < 0) {
        error = std::string("open /dev/null failed: ") + std::strerror(errno);
        return false;
    }

    dup2(devNull, STDIN_FILENO);
    dup2(devNull, STDOUT_FILENO);
    dup2(devNull, STDERR_FILENO);
    if (devNull > STDERR_FILENO) {
        close(devNull);
    }
    return true;
}

bool writePidFile(const std::string& path, std::string& error)
{
    if (path.empty()) {
        return true;
    }
    std::string directoryError;
    if (!ensureDirectory(dirnameOf(path), directoryError)) {
        error = directoryError;
        return false;
    }

    const int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) {
        error = path + ": " + std::strerror(errno);
        return false;
    }

    char buffer[32] = {};
    const int length = std::snprintf(buffer, sizeof(buffer), "%ld\n", static_cast<long>(getpid()));
    bool ok = true;
    if (length > 0) {
        size_t offset = 0;
        const size_t size = static_cast<size_t>(length);
        while (offset < size) {
            const ssize_t written = write(fd, buffer + offset, size - offset);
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
    }
    close(fd);
    if (!ok) {
        error = path + ": write failed";
    }
    return ok;
}

void removePidFile(const std::string& path)
{
    if (path.empty()) {
        return;
    }

    const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return;
    }

    char buffer[64] = {};
    const ssize_t readSize = read(fd, buffer, sizeof(buffer) - 1);
    close(fd);
    if (readSize <= 0) {
        return;
    }

    errno = 0;
    char* end = nullptr;
    const long pid = std::strtol(buffer, &end, 10);
    if (errno == 0 && end != nullptr && pid == static_cast<long>(getpid())) {
        unlink(path.c_str());
    }
}

bool existingInstance(const std::string& pidFile)
{
    if (pidFile.empty()) {
        return false;
    }
    std::string content;
    if (!readFile(pidFile, content)) {
        return false;
    }
    const long pid = std::strtol(trim(content).c_str(), nullptr, 10);
    if (pid <= 1) {
        return false;
    }
    std::string name;
    if (!readProcessName(static_cast<pid_t>(pid), name)) {
        return false;
    }
    return name.find("afx_thread_killer") != std::string::npos;
}

void handleQueue(KillQueue& queue, KernelController& kernel, const Config& config,
                 Logger& logger, SharedState& state,
                 std::unordered_map<pid_t, std::chrono::steady_clock::time_point>& lastSubmit)
{
    const std::vector<KillRequest> requests = queue.drain();
    const auto now = std::chrono::steady_clock::now();
    for (const KillRequest& request : requests) {
        auto it = lastSubmit.find(request.pid);
        if (it != lastSubmit.end()) {
            const auto age = std::chrono::duration_cast<std::chrono::milliseconds>(now - it->second);
            if (age.count() < kSubmitCooldownMs) {
                continue;
            }
        }

        std::string error;
        if (!kernel.submit(request.pid, config.enforcing, config.signalNumber, error)) {
            logger.error("提交杀死请求失败 pid=" + std::to_string(request.pid) + ": " + error,
                         "failed to submit kill request pid=" + std::to_string(request.pid) + ": " + error);
            requestStop(state);
            return;
        }

        lastSubmit[request.pid] = now;
        logger.info("已提交杀死请求 pid=" + std::to_string(request.pid) + " 进程=" + request.name +
                        " 类型=" + (request.zygote ? "ZyP" : "Native"),
                    "submitted kill request pid=" + std::to_string(request.pid) + " process=" +
                        request.name + " type=" + (request.zygote ? "ZyP" : "Native"));
    }

    if (lastSubmit.size() > 4096) {
        const auto cutoff = now - std::chrono::seconds(60);
        for (auto it = lastSubmit.begin(); it != lastSubmit.end();) {
            if (it->second < cutoff) {
                it = lastSubmit.erase(it);
            } else {
                ++it;
            }
        }
    }
}

void zygKillerLoop(SharedState& state, ForceStopQueue& queue, Logger& logger)
{
    prctl(PR_SET_NAME, "[AFX/ZygKiller]", 0, 0, 0);
    logger.info("[AFX/ZygKiller] 已启动", "[AFX/ZygKiller] started");

    while (!state.stop.load(std::memory_order_relaxed)) {
        std::string package;
        if (!queue.pop(package, state.stop)) {
            continue;
        }
        std::string error;
        if (forceStopPackage(package, error)) {
            logger.info("[AFX/ZygKiller] 已强制停止: " + package,
                        "[AFX/ZygKiller] force-stopped: " + package);
        } else {
            logger.warn("[AFX/ZygKiller] 强制停止失败 " + package + ": " + error,
                        "[AFX/ZygKiller] force-stop failed for " + package + ": " + error);
        }
    }

    logger.info("[AFX/ZygKiller] 已停止", "[AFX/ZygKiller] stopped");
}

void monitorLoop(SharedState& state, Logger& logger, const Config& config, int signalFd,
                 int queueFd, KillQueue& queue, KernelController& kernel)
{
    prctl(PR_SET_NAME, "[AFX/Monitor]", 0, 0, 0);

    std::vector<std::string> lastForeground;
    bool hasForeground = false;
    int failureCount = 0;
    std::unordered_map<pid_t, std::chrono::steady_clock::time_point> lastSubmit;
    auto nextPoll = std::chrono::steady_clock::now();

    while (!state.stop.load(std::memory_order_relaxed)) {
        try {
            const auto now = std::chrono::steady_clock::now();
            bool timeToPoll = now >= nextPoll;
            int timeout = 0;
            if (!timeToPoll) {
                const auto remaining =
                    std::chrono::duration_cast<std::chrono::milliseconds>(nextPoll - now).count();
                timeout = remaining > 0 ? static_cast<int>(remaining) : 0;
            }

            pollfd fds[2] = {};
            fds[0].fd = signalFd;
            fds[0].events = POLLIN;
            fds[1].fd = queueFd;
            fds[1].events = POLLIN;
            const int pollResult = poll(fds, 2, timeout);

            if (pollResult > 0) {
                if ((fds[1].revents & POLLIN) != 0) {
                    uint64_t value = 0;
                    while (read(queueFd, &value, sizeof(value)) < 0 && errno == EINTR) {
                    }
                    handleQueue(queue, kernel, config, logger, state, lastSubmit);
                    if (state.stop.load(std::memory_order_relaxed)) {
                        break;
                    }
                }
                if ((fds[0].revents & POLLIN) != 0) {
                    signalfd_siginfo signalInfo{};
                    const ssize_t readSize = read(signalFd, &signalInfo, sizeof(signalInfo));
                    if (readSize == static_cast<ssize_t>(sizeof(signalInfo))) {
                        if (signalInfo.ssi_signo == SIGTERM || signalInfo.ssi_signo == SIGINT) {
                            logger.info("收到退出信号，正在停止", "shutdown signal received");
                            requestStop(state);
                            break;
                        }
                        if (signalInfo.ssi_signo == SIGHUP) {
                            logger.warn("收到 SIGHUP，请重启服务以应用配置",
                                        "SIGHUP received; restart the service to apply config changes");
                        }
                    }
                }
            } else if (pollResult < 0) {
                if (errno == EINTR) {
                    continue;
                }
                logger.error(std::string("poll 失败: ") + std::strerror(errno),
                             std::string("poll failed: ") + std::strerror(errno));
                sleepInterruptible(1000, state.stop);
                continue;
            }

            if (!timeToPoll && pollResult != 0) {
                continue;
            }

            const ForegroundResult foreground = detectForeground();
            if (foreground.status == ForegroundStatus::Success) {
                if (!hasForeground || foreground.packages != lastForeground) {
                    const std::string value = foreground.packages.empty()
                                                  ? std::string("(none)")
                                                  : joinList(foreground.packages, ",");
                    logger.info("当前前台: " + value, "foreground: " + value);
                }
                hasForeground = true;
                lastForeground = foreground.packages;

                std::vector<std::string> zygoteTargets;
                std::vector<std::string> nativeTargets;
                computeActiveTargets(config, foreground.packages, zygoteTargets, nativeTargets);
                applyActiveTargets(state, logger, config, zygoteTargets, nativeTargets);
                failureCount = 0;
            } else {
                ++failureCount;
                if (failureCount == 1 || failureCount % 20 == 0) {
                    logger.warn("前台检测失败: " + foreground.error + "，已暂停杀死",
                                "foreground detection failed: " + foreground.error + "; killing paused");
                }
                applyActiveTargets(state, logger, config, {}, {});
            }

            nextPoll = std::chrono::steady_clock::now() +
                       std::chrono::milliseconds(config.pollIntervalMs);
        } catch (const std::exception& exception) {
            logger.error(std::string("监控异常: ") + exception.what(),
                         std::string("monitor exception: ") + exception.what());
            applyActiveTargets(state, logger, config, {}, {});
            sleepInterruptible(1000, state.stop);
            nextPoll = std::chrono::steady_clock::now() +
                       std::chrono::milliseconds(config.pollIntervalMs);
        } catch (...) {
            logger.error("监控未知异常", "monitor unknown exception");
            applyActiveTargets(state, logger, config, {}, {});
            sleepInterruptible(1000, state.stop);
            nextPoll = std::chrono::steady_clock::now() +
                       std::chrono::milliseconds(config.pollIntervalMs);
        }
    }
}

int checkConfig(const Config& config, const ConfigLoadResult& loadResult)
{
    for (const std::string& warning : loadResult.warnings) {
        std::cerr << "warning: " << warning << '\n';
    }

    std::cout << "config=" << config.sourcePath << '\n';
    std::cout << "ZyPKills=" << joinList(config.zygoteKills, ",") << '\n';
    std::cout << "NativeKills=" << joinList(config.nativeKills, ",") << '\n';
    std::cout << "Mode=" << modeName(config.enforcing) << '\n';
    std::cout << "Signal=" << config.signalNumber << " (" << signalName(config.signalNumber) << ")\n";
    std::cout << "LowMemMode=" << (config.lowMemMode ? "true" : "false") << '\n';
    std::cout << "CustomMode=" << (config.customMode ? "true" : "false") << '\n';
    std::cout << "CustomIntervalMs=" << config.customIntervalMs << '\n';
    std::cout << "Threads=" << config.threads << '\n';
    std::cout << "No-includes=" << joinList(config.excludes, ",") << '\n';
    std::cout << "LogFile=" << config.logFile << '\n';
    std::cout << "PidFile=" << config.pidFile << '\n';
    std::cout << "PollIntervalMs=" << config.pollIntervalMs << '\n';
    return 0;
}

void printUsage(const char* program)
{
    std::cerr << "Usage: " << program
              << " [--config PATH] [--foreground] [--check-config] [--version]\n";
}

}

}

using namespace afx;

int main(int argc, char** argv)
{
    std::string configPath;
    bool useDaemon = true;
    bool checkOnly = false;
    bool clientMode = false;
    bool clientWatch = false;

    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument == "-h" || argument == "--help") {
            printUsage(argv[0]);
            return 0;
        }
        if (argument == "--version") {
            std::cout << "AFX Killer : " << AFX_GIT_HASH << '\n';
            return 0;
        }
        if (argument == "-c" || argument == "--config") {
            if (i + 1 >= argc) {
                std::cerr << "error: missing value for " << argument << '\n';
                printUsage(argv[0]);
                return 2;
            }
            configPath = argv[++i];
            continue;
        }
        if (argument == "-d" || argument == "--daemon") {
            useDaemon = true;
            continue;
        }
        if (argument == "-f" || argument == "--foreground") {
            useDaemon = false;
            continue;
        }
        if (argument == "--check-config") {
            checkOnly = true;
            continue;
        }
        if (argument == "--client") {
            if (i + 1 < argc) {
                clientWatch = std::string(argv[++i]) == "watch";
            }
            clientMode = true;
            continue;
        }

        std::cerr << "error: unknown option " << argument << '\n';
        printUsage(argv[0]);
        return 2;
    }

    if (clientMode) {
        return runControlClient(kControlSocketPath, clientWatch) == 0 ? 0 : 1;
    }

    if (configPath.empty()) {
        configPath = findDefaultConfig();
    }

    Config config;
    const ConfigLoadResult loadResult = loadConfig(configPath, config);
    if (!loadResult.ok) {
        for (const std::string& warning : loadResult.warnings) {
            std::cerr << "warning: " << warning << '\n';
        }
        std::cerr << "error: " << loadResult.error << '\n';
        if (!checkOnly) {
            updateModuleStatus("启动失败 · 配置读取失败: " + loadResult.error);
        }
        return 1;
    }

    if (checkOnly) {
        return checkConfig(config, loadResult);
    }

    if (existingInstance(config.pidFile)) {
        std::cerr << "another instance is already running\n";
        return 0;
    }

    const bool chinese = isChineseLocale();

    std::string directoryError;
    if (!ensureDirectory(dirnameOf(config.logFile), directoryError)) {
        std::cerr << "warning: cannot create log directory: " << directoryError << '\n';
    }
    if (!ensureDirectory(dirnameOf(config.pidFile), directoryError)) {
        std::cerr << "warning: cannot create pid directory: " << directoryError << '\n';
    }

    std::string archiveError;
    const std::string bootMarker = config.logFile + ".boot";
    if (!archiveLogForPreviousBoot(config.logFile, bootMarker, archiveError)) {
        std::cerr << "warning: cannot archive previous boot log: " << archiveError << '\n';
    }

    Logger logger;
    std::string logError;
    if (!logger.open(config.logFile, chinese, logError)) {
        std::cerr << "warning: cannot open log file: " << logError << '\n';
    }

    for (const std::string& warning : loadResult.warnings) {
        logger.warn("配置警告: " + warning, "config warning: " + warning);
    }

    if (useDaemon) {
        std::string daemonError;
        if (!daemonize(daemonError)) {
            std::cerr << "error: " << daemonError << '\n';
            return 1;
        }
    }

    std::string oomError;
    if (setOomScoreAdj("-1000", oomError)) {
        logger.info("已设置 oom_score_adj=-1000", "oom_score_adj set to -1000");
    } else {
        logger.warn("无法设置 oom_score_adj: " + oomError,
                    "cannot set oom_score_adj: " + oomError);
    }

    sigset_t signalMask;
    sigemptyset(&signalMask);
    sigaddset(&signalMask, SIGTERM);
    sigaddset(&signalMask, SIGINT);
    sigaddset(&signalMask, SIGHUP);

    if (pthread_sigmask(SIG_BLOCK, &signalMask, nullptr) != 0) {
        logger.error("阻塞信号失败", "failed to block signals");
        return 1;
    }

    const int signalFd = signalfd(-1, &signalMask, SFD_CLOEXEC | SFD_NONBLOCK);
    if (signalFd < 0) {
        updateModuleStatus("启动失败 · signalfd: " + std::string(std::strerror(errno)));
        logger.error("signalfd 创建失败: " + std::string(std::strerror(errno)),
                     "signalfd failed: " + std::string(std::strerror(errno)));
        return 1;
    }

    const int queueFd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (queueFd < 0) {
        updateModuleStatus("启动失败 · eventfd: " + std::string(std::strerror(errno)));
        logger.error("eventfd 创建失败: " + std::string(std::strerror(errno)),
                     "eventfd failed: " + std::string(std::strerror(errno)));
        close(signalFd);
        return 1;
    }

    const std::string executable = readLink("/proc/self/exe");
    std::string moduleDir = executable.empty() ? dirnameOf(configPath) : dirnameOf(executable);
    if (moduleDir.size() >= 4 && moduleDir.compare(moduleDir.size() - 4, 4, "/bin") == 0) {
        moduleDir = dirnameOf(moduleDir);
    }

    const bool signatureEnforced = moduleSignatureEnforced();
    const bool kpmSupported = detectKpmSupport();
    const bool kpmPresent = kpmFilePresent(moduleDir);
    const bool koAvailable = KernelController::koAvailableForCurrentKmi(moduleDir);
    const std::string currentKmi = KernelController::currentKmi();
    const bool devicePresent = fileExists("/dev/afx-killer");
    std::string backend = devicePresent ? "KPM" : "KO";

    KernelController kernel;
    std::string kernelError;
    bool kernelReady = false;

    if (signatureEnforced || !koAvailable) {
        backend = "KPM";
        const std::string reason = signatureEnforced
                                       ? std::string("内核启用模块签名")
                                       : ("KMI " + currentKmi + " 使用KPM");
        if (kpmSupported && kpmPresent) {
            updateModuleStatus("未启动 · " + reason + "，使用KPM");
            logger.warn(reason + "，跳过 KO，使用 KPM", reason + "; skipping KO, using KPM");
            std::string kpmError;
            kernelReady = kernel.initializeKpm(moduleDir, logger, kpmError);
            if (!kernelReady) {
                kernelError = reason + "; KPM: " + kpmError;
            }
        } else if (!kpmSupported) {
            kernelError = reason + "; Ksud KPM unavailable";
        } else {
            kernelError = reason + "; KPM file missing";
        }
    } else {
        kernelReady = kernel.initialize(moduleDir, logger, true, 5000, kernelError);
        if (!kernelReady) {
            const std::string koError = kernelError;
            if (kpmSupported && kpmPresent) {
                updateModuleStatus("未启动 · KO加载失败，尝试KPM模式");
                logger.warn("KO 加载失败，尝试 KPM 模式: " + koError,
                            "KO load failed; trying KPM mode: " + koError);
                backend = "KPM";
                std::string kpmError;
                kernelReady = kernel.initializeKpm(moduleDir, logger, kpmError);
                if (!kernelReady) {
                    kernelError = koError + "; KPM: " + kpmError;
                }
            } else if (!kpmSupported) {
                kernelError = koError + "; Ksud KPM unavailable";
            } else {
                kernelError = koError + "; KPM file missing";
            }
        }
    }

    if (!kernelReady) {
        updateModuleStatus("启动失败 · " + kernelError);
        logger.error("内核模块初始化失败: " + kernelError,
                     "kernel module initialization failed: " + kernelError);
        close(queueFd);
        close(signalFd);
        return 1;
    }

    updateModuleStatus("运行中 · " + backend + " · " + currentKmi + " · " + modeName(config.enforcing));

    std::string pidError;
    if (!writePidFile(config.pidFile, pidError)) {
        logger.warn("写入 PID 文件失败: " + pidError, "cannot write pid file: " + pidError);
    }

    SharedState state;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        state.excludes = config.excludes;
        state.enforcing = config.enforcing;
    }
    KillQueue queue(queueFd);
    ForceStopQueue forceStopQueue;

    logger.info("启动 pid=" + std::to_string(static_cast<long>(getpid())) +
                    " ppid=" + std::to_string(static_cast<long>(getppid())) +
                    " pgid=" + std::to_string(static_cast<long>(getpgrp())) +
                    " sid=" + std::to_string(static_cast<long>(getsid(0))) +
                    " config=" + config.sourcePath,
                "starting pid=" + std::to_string(static_cast<long>(getpid())) +
                    " ppid=" + std::to_string(static_cast<long>(getppid())) +
                    " pgid=" + std::to_string(static_cast<long>(getpgrp())) +
                    " sid=" + std::to_string(static_cast<long>(getsid(0))) +
                    " config=" + config.sourcePath);
    logger.info("模式=" + modeName(config.enforcing) + " ZyPKills=" +
                    joinList(config.zygoteKills, ",") + " NativeKills=" +
                    joinList(config.nativeKills, ",") + " 间隔=" +
                    std::to_string(config.pollIntervalMs) + "ms",
                "mode=" + modeName(config.enforcing) + " ZyPKills=" +
                    joinList(config.zygoteKills, ",") + " NativeKills=" +
                    joinList(config.nativeKills, ",") + " interval=" +
                    std::to_string(config.pollIntervalMs) + "ms");
    logger.info("信号=" + signalName(config.signalNumber) + " 线程=" +
                    std::to_string(config.threads) + " 排除=" +
                    (config.excludes.empty() ? std::string("(none)")
                                             : joinList(config.excludes, ",")),
                "signal=" + signalName(config.signalNumber) + " threads=" +
                    std::to_string(config.threads) + " excludes=" +
                    (config.excludes.empty() ? std::string("(none)")
                                             : joinList(config.excludes, ",")));

    if (geteuid() != 0) {
        logger.warn("当前不是 root，无法杀死其他应用", "not running as root; killing will likely fail");
    }

    std::vector<std::thread> workers;
    workers.reserve(static_cast<size_t>(config.threads));
    try {
        for (int index = 1; index <= config.threads; ++index) {
            workers.emplace_back(scannerLoop, std::ref(state), std::ref(queue),
                                 std::ref(forceStopQueue), std::ref(logger),
                                 index, config.threads, config.pollIntervalMs);
        }
    } catch (const std::exception& exception) {
        logger.error("启动工作线程失败: " + std::string(exception.what()),
                     "failed to start worker thread: " + std::string(exception.what()));
        updateModuleStatus("启动失败 · 工作线程创建失败");
        requestStop(state);
        for (std::thread& worker : workers) {
            if (worker.joinable()) {
                worker.join();
            }
        }
        kernel.close();
        removePidFile(config.pidFile);
        close(queueFd);
        close(signalFd);
        return 1;
    }

    std::thread zygKiller;
    try {
        zygKiller = std::thread(zygKillerLoop, std::ref(state), std::ref(forceStopQueue), std::ref(logger));
    } catch (const std::exception& exception) {
        logger.error("启动 ZygKiller 线程失败: " + std::string(exception.what()),
                     "failed to start ZygKiller thread: " + std::string(exception.what()));
        updateModuleStatus("启动失败 · ZygKiller 创建失败");
        requestStop(state);
        for (std::thread& worker : workers) {
            if (worker.joinable()) {
                worker.join();
            }
        }
        kernel.close();
        removePidFile(config.pidFile);
        close(queueFd);
        close(signalFd);
        return 1;
    }

    if (!writeDaemonStatus(moduleDir, backend, currentKmi, config.enforcing, config.threads,
                           backend == "KO", backend == "KPM", 1, config.threads + 2)) {
        logger.warn("写入状态文件失败", "failed to write status file");
    }

    std::thread controlThread;
    try {
        auto statusProvider = [moduleDir, backend, currentKmi, enforcing = config.enforcing,
                               threads = config.threads]() {
            return buildDaemonStatus(moduleDir, backend, currentKmi, enforcing, threads,
                                     backend == "KO", backend == "KPM", 1, threads + 2);
        };
        controlThread = std::thread(controlServerLoop, kControlSocketPath, statusProvider,
                                    std::cref(state.stop), std::ref(logger));
    } catch (const std::exception& exception) {
        logger.warn("启动控制 Socket 失败: " + std::string(exception.what()),
                    "failed to start control socket: " + std::string(exception.what()));
    }

    monitorLoop(state, logger, config, signalFd, queueFd, queue, kernel);

    requestStop(state);
    for (std::thread& worker : workers) {
        if (worker.joinable()) {
            worker.join();
        }
    }
    if (zygKiller.joinable()) {
        zygKiller.join();
    }
    if (controlThread.joinable()) {
        controlThread.join();
    }

    kernel.close();
    removePidFile(config.pidFile);
    close(queueFd);
    close(signalFd);
    logger.info("已停止", "stopped");
    updateModuleStatus("未启动 · 服务已停止");
    return 0;
}
