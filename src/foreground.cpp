#include "foreground.hpp"

#include "util.hpp"

#include <cerrno>
#include <chrono>
#include <cctype>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <string>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <unordered_set>
#include <vector>

namespace afx {
namespace {

constexpr size_t kMaxCommandOutput = 8 * 1024 * 1024;

bool runCommand(const std::vector<std::string>& args, int timeoutMs, std::string& output, std::string& error)
{
    if (args.empty()) {
        error = "empty command";
        return false;
    }

    int pipeFds[2] = {-1, -1};
    if (pipe(pipeFds) != 0) {
        error = std::string("pipe failed: ") + std::strerror(errno);
        return false;
    }

    fcntl(pipeFds[0], F_SETFD, FD_CLOEXEC);
    fcntl(pipeFds[1], F_SETFD, FD_CLOEXEC);

    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (const std::string& arg : args) {
        argv.push_back(const_cast<char*>(arg.c_str()));
    }
    argv.push_back(nullptr);

    const pid_t pid = fork();
    if (pid < 0) {
        error = std::string("fork failed: ") + std::strerror(errno);
        close(pipeFds[0]);
        close(pipeFds[1]);
        return false;
    }

    if (pid == 0) {
        const int devNull = open("/dev/null", O_RDWR);
        if (devNull >= 0) {
            dup2(devNull, STDERR_FILENO);
            if (devNull > STDERR_FILENO) {
                close(devNull);
            }
        }
        if (dup2(pipeFds[1], STDOUT_FILENO) < 0) {
            _exit(127);
        }
        close(pipeFds[0]);
        close(pipeFds[1]);
        execv(argv[0], argv.data());
        _exit(127);
    }

    close(pipeFds[1]);

    const int flags = fcntl(pipeFds[0], F_GETFL, 0);
    if (flags >= 0) {
        fcntl(pipeFds[0], F_SETFL, flags | O_NONBLOCK);
    }

    using Clock = std::chrono::steady_clock;
    const Clock::time_point deadline = Clock::now() + std::chrono::milliseconds(timeoutMs);

    bool timedOut = false;
    bool readFailed = false;
    bool tooLarge = false;
    char buffer[8192];

    for (;;) {
        const Clock::time_point now = Clock::now();
        if (now >= deadline) {
            timedOut = true;
            break;
        }

        int remaining = static_cast<int>(
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count());
        if (remaining < 0) {
            remaining = 0;
        }

        pollfd pfd{};
        pfd.fd = pipeFds[0];
        pfd.events = POLLIN;
        const int pollResult = poll(&pfd, 1, remaining);
        if (pollResult < 0) {
            if (errno == EINTR) {
                continue;
            }
            readFailed = true;
            break;
        }
        if (pollResult == 0) {
            timedOut = true;
            break;
        }

        if ((pfd.revents & (POLLIN | POLLHUP | POLLERR)) == 0) {
            continue;
        }

        const ssize_t readSize = read(pipeFds[0], buffer, sizeof(buffer));
        if (readSize > 0) {
            output.append(buffer, static_cast<size_t>(readSize));
            if (output.size() >= kMaxCommandOutput) {
                tooLarge = true;
                break;
            }
            continue;
        }
        if (readSize == 0) {
            break;
        }
        if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) {
            continue;
        }
        readFailed = true;
        break;
    }

    close(pipeFds[0]);

    if (timedOut || tooLarge) {
        kill(pid, SIGKILL);
    }

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            status = 0;
            break;
        }
    }

    if (timedOut) {
        error = "command timed out";
        return false;
    }
    if (tooLarge) {
        error = "command output too large";
        return false;
    }
    if (readFailed) {
        error = "command read failed";
        return false;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        error = "command failed";
        return false;
    }
    return true;
}

bool isUserToken(const std::string& token)
{
    if (token.size() < 2 || token[0] != 'u') {
        return false;
    }
    for (size_t i = 1; i < token.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(token[i]))) {
            return false;
        }
    }
    return true;
}

std::string packageFromComponent(std::string token)
{
    while (!token.empty()) {
        const char last = token.back();
        if (last == '}' || last == ',' || last == ';' || last == ')' || last == ']') {
            token.pop_back();
            continue;
        }
        break;
    }
    while (!token.empty()) {
        const char first = token.front();
        if (first == '{' || first == '(' || first == '[') {
            token.erase(token.begin());
            continue;
        }
        break;
    }

    const size_t slash = token.find('/');
    if (slash == std::string::npos || slash == 0) {
        return {};
    }

    const std::string package = token.substr(0, slash);
    if (package.empty()) {
        return {};
    }

    const unsigned char first = static_cast<unsigned char>(package.front());
    if (!std::isalpha(first) && first != '_') {
        return {};
    }

    for (char ch : package) {
        const unsigned char uch = static_cast<unsigned char>(ch);
        if (!std::isalnum(uch) && ch != '.' && ch != '_' && ch != '-') {
            return {};
        }
    }
    return package;
}

std::vector<std::string> splitTokens(const std::string& line)
{
    std::vector<std::string> tokens;
    size_t position = 0;
    while (position < line.size()) {
        while (position < line.size() &&
               std::isspace(static_cast<unsigned char>(line[position]))) {
            ++position;
        }
        if (position >= line.size()) {
            break;
        }
        const size_t begin = position;
        while (position < line.size() &&
               !std::isspace(static_cast<unsigned char>(line[position]))) {
            ++position;
        }
        tokens.emplace_back(line.substr(begin, position - begin));
    }
    return tokens;
}

std::string extractPackage(const std::string& line)
{
    const std::vector<std::string> tokens = splitTokens(line);

    for (size_t i = 0; i + 1 < tokens.size(); ++i) {
        if (!isUserToken(tokens[i])) {
            continue;
        }
        const std::string package = packageFromComponent(tokens[i + 1]);
        if (!package.empty()) {
            return package;
        }
    }

    for (const std::string& token : tokens) {
        if (token.find('/') == std::string::npos) {
            continue;
        }
        const std::string package = packageFromComponent(token);
        if (!package.empty()) {
            return package;
        }
    }
    return {};
}

bool isForegroundLine(const std::string& line)
{
    const bool genericResumed =
        line.find("ResumedActivity:") != std::string::npos &&
        line.find("LastResumedActivity") == std::string::npos;
    const bool genericFocused =
        line.find("FocusedActivity:") != std::string::npos &&
        line.find("LastFocusedActivity") == std::string::npos;

    return line.find("topResumedActivity=") != std::string::npos ||
           line.find("mResumedActivity:") != std::string::npos ||
           line.find("mResumedActivity=") != std::string::npos ||
           genericResumed ||
           genericFocused ||
           line.find("mFocusedActivity=") != std::string::npos ||
           line.find("mCurrentFocus=") != std::string::npos ||
           line.find("mFocusedApp=") != std::string::npos;
}

std::vector<std::string> parseForegroundPackages(const std::string& dump)
{
    std::vector<std::string> packages;
    std::unordered_set<std::string> seen;

    size_t position = 0;
    while (position <= dump.size()) {
        const size_t newline = dump.find('\n', position);
        const size_t end = newline == std::string::npos ? dump.size() : newline;
        std::string line = dump.substr(position, end - position);
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        if (isForegroundLine(line)) {
            const std::string package = extractPackage(line);
            if (!package.empty() && seen.insert(package).second) {
                packages.push_back(package);
            }
        }

        if (newline == std::string::npos) {
            break;
        }
        position = newline + 1;
    }
    return packages;
}

bool hasExplicitNullForeground(const std::string& dump)
{
    static const char* markers[] = {
        "topResumedActivity=null",
        "mResumedActivity: null",
        "mResumedActivity:null",
        "mResumedActivity= null",
        "mResumedActivity=null",
        "mFocusedActivity: null",
        "mFocusedActivity:null",
        "mCurrentFocus=null",
        "mCurrentFocus= null",
        "mFocusedApp=null",
        "mFocusedApp= null",
    };

    for (const char* marker : markers) {
        if (dump.find(marker) != std::string::npos) {
            return true;
        }
    }
    return false;
}

}

ForegroundResult detectForeground()
{
    ForegroundResult result;

    std::string dump;
    std::string activityError;
    if (runCommand({"/system/bin/dumpsys", "activity", "activities"}, 2000, dump, activityError)) {
        result.packages = parseForegroundPackages(dump);
        if (!result.packages.empty()) {
            result.status = ForegroundStatus::Success;
            return result;
        }
        if (hasExplicitNullForeground(dump)) {
            result.status = ForegroundStatus::Success;
            return result;
        }
        activityError = "no foreground activity found";
    }

    dump.clear();
    std::string windowError;
    if (runCommand({"/system/bin/dumpsys", "window", "windows"}, 2000, dump, windowError)) {
        result.packages = parseForegroundPackages(dump);
        if (!result.packages.empty()) {
            result.status = ForegroundStatus::Success;
            return result;
        }
        if (hasExplicitNullForeground(dump)) {
            result.status = ForegroundStatus::Success;
            return result;
        }
        windowError = "no focused window found";
    }

    result.status = ForegroundStatus::Failure;
    result.error = "activity: " + activityError + "; window: " + windowError;
    return result;
}

}
