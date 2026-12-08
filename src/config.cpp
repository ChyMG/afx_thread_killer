#include "config.hpp"

#include "util.hpp"

#include <cctype>
#include <cerrno>
#include <climits>
#include <csignal>
#include <cstdlib>
#include <fstream>
#include <string>
#include <unistd.h>
#include <utility>

namespace afx {
namespace {

std::string normalizeKey(const std::string& key)
{
    std::string result;
    for (char ch : key) {
        const unsigned char uch = static_cast<unsigned char>(ch);
        if (ch == '-' || ch == '_' || ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            continue;
        }
        result.push_back(static_cast<char>(std::tolower(uch)));
    }
    return result;
}

bool parseInteger(const std::string& text, long& value)
{
    const std::string cleaned = trim(text);
    if (cleaned.empty()) {
        return false;
    }

    errno = 0;
    char* end = nullptr;
    const long parsed = std::strtol(cleaned.c_str(), &end, 10);
    if (errno != 0 || end == nullptr || *end != '\0') {
        return false;
    }
    value = parsed;
    return true;
}

bool parseBoolean(const std::string& text, bool& value)
{
    const std::string cleaned = toLower(trim(text));
    if (cleaned == "true" || cleaned == "1" || cleaned == "yes" || cleaned == "on") {
        value = true;
        return true;
    }
    if (cleaned == "false" || cleaned == "0" || cleaned == "no" || cleaned == "off") {
        value = false;
        return true;
    }
    return false;
}

int signalFromName(const std::string& name)
{
    static const std::pair<const char*, int> signals[] = {
        {"hup", SIGHUP},   {"int", SIGINT},   {"quit", SIGQUIT}, {"ill", SIGILL},
        {"trap", SIGTRAP}, {"abrt", SIGABRT}, {"bus", SIGBUS},   {"fpe", SIGFPE},
        {"kill", SIGKILL}, {"usr1", SIGUSR1}, {"segv", SIGSEGV}, {"usr2", SIGUSR2},
        {"pipe", SIGPIPE}, {"alrm", SIGALRM}, {"term", SIGTERM}, {"stkflt", SIGSTKFLT},
        {"chld", SIGCHLD}, {"cont", SIGCONT}, {"stop", SIGSTOP}, {"tstp", SIGTSTP},
        {"ttin", SIGTTIN}, {"ttou", SIGTTOU}, {"urg", SIGURG},   {"xcpu", SIGXCPU},
        {"xfsz", SIGXFSZ}, {"vtalrm", SIGVTALRM}, {"prof", SIGPROF}, {"winch", SIGWINCH},
        {"io", SIGIO},     {"pwr", SIGPWR},   {"sys", SIGSYS},
    };

    for (const auto& entry : signals) {
        if (name == entry.first) {
            return entry.second;
        }
    }
    return -1;
}

bool parseSignal(const std::string& text, int& signalNumber, std::string& warning)
{
    std::string value = trim(text);
    if (!value.empty() && value.front() == '-') {
        value = trim(value.substr(1));
    }

    std::string name = toLower(value);
    if (name.rfind("sig", 0) == 0) {
        name = name.substr(3);
    }

    if (name.empty()) {
        warning = "empty Signal value; using SIGKILL";
        return false;
    }

    if (allDigits(name)) {
        errno = 0;
        char* end = nullptr;
        const long parsed = std::strtol(name.c_str(), &end, 10);
        if (errno == 0 && end != nullptr && *end == '\0' && parsed >= 1 && parsed <= 64) {
            signalNumber = static_cast<int>(parsed);
            return true;
        }
        warning = "invalid Signal value '" + text + "'; using SIGKILL";
        return false;
    }

    const int parsed = signalFromName(name);
    if (parsed > 0) {
        signalNumber = parsed;
        return true;
    }

    warning = "unknown Signal value '" + text + "'; using SIGKILL";
    return false;
}

int clampInt(long value, int minimum, int maximum)
{
    if (value < minimum) {
        return minimum;
    }
    if (value > maximum) {
        return maximum;
    }
    return static_cast<int>(value);
}

}

ConfigLoadResult loadConfig(const std::string& path, Config& config)
{
    ConfigLoadResult result;
    config = Config{};
    config.sourcePath = path;

    std::ifstream input(path);
    if (!input.is_open()) {
        result.error = "cannot open config file: " + path;
        return result;
    }

    std::string line;
    int lineNumber = 0;
    while (std::getline(input, line)) {
        ++lineNumber;
        if (lineNumber == 1 && line.size() >= 3 &&
            static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB &&
            static_cast<unsigned char>(line[2]) == 0xBF) {
            line.erase(0, 3);
        }

        std::string cleaned = trim(stripInlineComment(line));
        if (cleaned.empty()) {
            continue;
        }

        const size_t equals = cleaned.find('=');
        if (equals == std::string::npos) {
            result.warnings.push_back("line " + std::to_string(lineNumber) + " ignored: missing '='");
            continue;
        }

        const std::string originalKey = trim(cleaned.substr(0, equals));
        const std::string value = unquote(cleaned.substr(equals + 1));
        const std::string key = normalizeKey(originalKey);

        if (key == "zypkills" || key == "zygpkills" || key == "zygotekills") {
            config.zygoteKills = splitList(value);
        } else if (key == "nativekills") {
            config.nativeKills = splitList(value);
        } else if (key == "kills") {
            config.zygoteKills = splitList(value);
            result.warnings.push_back("line " + std::to_string(lineNumber) +
                                      ": KILLs is deprecated; use ZyPKills and NativeKills");
        } else if (key == "mode") {
            const std::string mode = toLower(trim(value));
            if (mode == "enforcing" || mode == "force") {
                config.enforcing = true;
            } else if (mode == "permissive" || mode == "compat") {
                config.enforcing = false;
            } else {
                result.warnings.push_back("line " + std::to_string(lineNumber) +
                                          ": invalid Mode '" + value + "'; using Enforcing");
                config.enforcing = true;
            }
        } else if (key == "signal") {
            std::string warning;
            if (!parseSignal(value, config.signalNumber, warning)) {
                result.warnings.push_back("line " + std::to_string(lineNumber) + ": " + warning);
            }
        } else if (key == "lowmemmode") {
            bool parsed = true;
            if (!parseBoolean(value, parsed)) {
                result.warnings.push_back("line " + std::to_string(lineNumber) +
                                          ": invalid LowMemMode '" + value + "'; using true");
                parsed = true;
            }
            config.lowMemMode = parsed;
        } else if (key == "custommode") {
            bool parsed = false;
            if (!parseBoolean(value, parsed)) {
                result.warnings.push_back("line " + std::to_string(lineNumber) +
                                          ": invalid CustomMode '" + value + "'; using false");
                parsed = false;
            }
            config.customMode = parsed;
        } else if (key == "customintervalms") {
            long parsed = 0;
            if (!parseInteger(value, parsed)) {
                result.warnings.push_back("line " + std::to_string(lineNumber) +
                                          ": invalid CustomIntervalMs '" + value + "'");
            } else {
                config.customIntervalMs = clampInt(parsed, 0, 60000);
            }
        } else if (key == "threads") {
            long parsed = 0;
            if (!parseInteger(value, parsed)) {
                result.warnings.push_back("line " + std::to_string(lineNumber) +
                                          ": invalid Threads '" + value + "'; using 2");
            } else if (parsed < 1) {
                result.warnings.push_back("line " + std::to_string(lineNumber) +
                                          ": Threads must be at least 1; using 1");
                config.threads = 1;
            } else if (parsed > 64) {
                result.warnings.push_back("line " + std::to_string(lineNumber) +
                                          ": Threads is too large; using 64");
                config.threads = 64;
            } else {
                config.threads = static_cast<int>(parsed);
            }
        } else if (key == "noincludes") {
            config.excludes = splitList(value);
        } else if (key == "logfile") {
            config.logFile = value;
        } else if (key == "pidfile") {
            config.pidFile = value;
        } else {
            result.warnings.push_back("line " + std::to_string(lineNumber) +
                                      ": unknown key '" + originalKey + "'");
        }
    }

    if (config.zygoteKills.empty() && config.nativeKills.empty()) {
        result.warnings.push_back("ZyPKills and NativeKills are empty; nothing will be killed");
    }

    if (config.customMode && config.lowMemMode) {
        config.lowMemMode = false;
        result.warnings.push_back("CustomMode and LowMemMode are mutually exclusive; LowMemMode disabled");
    }

    if (config.customMode) {
        config.pollIntervalMs = clampInt(config.customIntervalMs, 0, 60000);
    } else if (config.lowMemMode) {
        config.pollIntervalMs = 200;
    } else {
        config.pollIntervalMs = 1000;
    }

    if (config.logFile.empty()) {
        config.logFile = "/sdcard/AFX/AFXThreadKiller.log";
    }
    if (config.pidFile.empty()) {
        config.pidFile = "/sdcard/AFX/AFXThreadKiller.pid";
    }

    result.ok = true;
    return result;
}

std::string findDefaultConfig()
{
    static const char* candidates[] = {
        "/data/adb/modules/afx_thread_killer/config/config",
        "/data/adb/modules_update/afx_thread_killer/config/config",
        "./config/config",
    };

    for (const char* path : candidates) {
        if (access(path, R_OK) == 0) {
            return path;
        }
    }
    return candidates[0];
}

std::string signalName(int signalNumber)
{
    switch (signalNumber) {
    case SIGHUP:
        return "SIGHUP";
    case SIGINT:
        return "SIGINT";
    case SIGQUIT:
        return "SIGQUIT";
    case SIGILL:
        return "SIGILL";
    case SIGTRAP:
        return "SIGTRAP";
    case SIGABRT:
        return "SIGABRT";
    case SIGBUS:
        return "SIGBUS";
    case SIGFPE:
        return "SIGFPE";
    case SIGKILL:
        return "SIGKILL";
    case SIGUSR1:
        return "SIGUSR1";
    case SIGSEGV:
        return "SIGSEGV";
    case SIGUSR2:
        return "SIGUSR2";
    case SIGPIPE:
        return "SIGPIPE";
    case SIGALRM:
        return "SIGALRM";
    case SIGTERM:
        return "SIGTERM";
    case SIGSTKFLT:
        return "SIGSTKFLT";
    case SIGCHLD:
        return "SIGCHLD";
    case SIGCONT:
        return "SIGCONT";
    case SIGSTOP:
        return "SIGSTOP";
    case SIGTSTP:
        return "SIGTSTP";
    case SIGTTIN:
        return "SIGTTIN";
    case SIGTTOU:
        return "SIGTTOU";
    case SIGURG:
        return "SIGURG";
    case SIGXCPU:
        return "SIGXCPU";
    case SIGXFSZ:
        return "SIGXFSZ";
    case SIGVTALRM:
        return "SIGVTALRM";
    case SIGPROF:
        return "SIGPROF";
    case SIGWINCH:
        return "SIGWINCH";
    case SIGIO:
        return "SIGIO";
    case SIGPWR:
        return "SIGPWR";
    case SIGSYS:
        return "SIGSYS";
    default:
        return "SIG" + std::to_string(signalNumber);
    }
}

std::string modeName(bool enforcing)
{
    return enforcing ? "Enforcing" : "Permissive";
}

}
