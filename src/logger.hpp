#pragma once

#include <mutex>
#include <string>

namespace afx {

std::string tr(const std::string& chinese, const std::string& english);
bool logIsChinese();

class Logger {
public:
    Logger() = default;
    ~Logger();

    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    bool open(const std::string& path, bool chinese, std::string& error);
    void close();

    void info(const std::string& chinese, const std::string& english);
    void warn(const std::string& chinese, const std::string& english);
    void error(const std::string& chinese, const std::string& english);

private:
    void write(const char* level, const std::string& message);

    std::mutex mutex_;
    int fd_ = -1;
};

bool archiveLogFile(const std::string& path, std::string& error);
bool archiveLogForPreviousBoot(const std::string& logPath, const std::string& markerPath, std::string& error);

}
