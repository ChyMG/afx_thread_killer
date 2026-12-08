#include "logger.hpp"

#include "util.hpp"

#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

namespace afx {
namespace {

std::atomic<bool> g_chinese{false};

void writeAll(int fd, const char* data, size_t size)
{
    size_t offset = 0;
    while (offset < size) {
        const ssize_t written = ::write(fd, data + offset, size - offset);
        if (written > 0) {
            offset += static_cast<size_t>(written);
            continue;
        }
        if (written < 0 && errno == EINTR) {
            continue;
        }
        break;
    }
}

std::string timestampForFile()
{
    timespec now{};
    clock_gettime(CLOCK_REALTIME, &now);
    tm local{};
    localtime_r(&now.tv_sec, &local);
    char buffer[32] = {};
    std::strftime(buffer, sizeof(buffer), "%Y%m%d-%H%M%S", &local);
    return std::string(buffer);
}

}

std::string tr(const std::string& chinese, const std::string& english)
{
    return g_chinese.load(std::memory_order_relaxed) ? chinese : english;
}

bool logIsChinese()
{
    return g_chinese.load(std::memory_order_relaxed);
}


std::string readBootId()
{
    std::string value;
    if (!readFile("/proc/sys/kernel/random/boot_id", value)) {
        return {};
    }
    return trim(value);
}

bool writeMarker(const std::string& path, const std::string& value, std::string& error)
{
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
    const std::string data = value + "\n";
    const ssize_t written = write(fd, data.data(), data.size());
    const int savedErrno = errno;
    close(fd);
    if (written != static_cast<ssize_t>(data.size())) {
        error = path + ": " + std::strerror(savedErrno);
        return false;
    }
    return true;
}

Logger::~Logger()
{
    close();
}

bool Logger::open(const std::string& path, bool chinese, std::string& error)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }

    g_chinese.store(chinese, std::memory_order_relaxed);

    if (path.empty()) {
        return true;
    }

    std::string directoryError;
    if (!ensureDirectory(dirnameOf(path), directoryError)) {
        error = directoryError;
        return false;
    }

    const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    if (fd < 0) {
        error = path + ": " + std::strerror(errno);
        return false;
    }
    fd_ = fd;
    return true;
}

void Logger::close()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
}

void Logger::info(const std::string& chinese, const std::string& english)
{
    write("I", tr(chinese, english));
}

void Logger::warn(const std::string& chinese, const std::string& english)
{
    write("W", tr(chinese, english));
}

void Logger::error(const std::string& chinese, const std::string& english)
{
    write("E", tr(chinese, english));
}

void Logger::write(const char* level, const std::string& message)
{
    timespec now{};
    clock_gettime(CLOCK_REALTIME, &now);

    tm local{};
    localtime_r(&now.tv_sec, &local);

    char date[32] = {};
    std::strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", &local);

    char stamp[48] = {};
    std::snprintf(stamp, sizeof(stamp), "%s.%03ld", date, now.tv_nsec / 1000000L);

    char threadName[16] = {};
    prctl(PR_GET_NAME, threadName, 0, 0, 0);
    std::string thread = threadName[0] ? std::string(threadName) : std::string("-");
    std::string line = std::string(stamp) + " [" + level + "] [" + thread + "] " + message;
    if (line.empty() || line.back() != '\n') {
        line.push_back('\n');
    }

    std::lock_guard<std::mutex> lock(mutex_);
    if (fd_ >= 0) {
        writeAll(fd_, line.data(), line.size());
        return;
    }
    std::fwrite(line.data(), 1, line.size(), stderr);
    std::fflush(stderr);
}

bool archiveLogFile(const std::string& path, std::string& error)
{
    if (path.empty() || !fileExists(path)) {
        return true;
    }

    struct stat info {};
    if (stat(path.c_str(), &info) != 0) {
        error = path + ": " + std::strerror(errno);
        return false;
    }
    if (info.st_size <= 0) {
        return true;
    }

    const int input = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (input < 0) {
        error = path + ": " + std::strerror(errno);
        return false;
    }

    const std::string base = path + "." + timestampForFile();
    std::string outputPath = base + ".gz";
    for (int suffix = 1; fileExists(outputPath); ++suffix) {
        outputPath = base + "-" + std::to_string(suffix) + ".gz";
    }

    gzFile output = gzopen(outputPath.c_str(), "wb");
    if (output == nullptr) {
        close(input);
        error = outputPath + ": gzopen failed";
        return false;
    }

    char buffer[32768];
    bool ok = true;
    for (;;) {
        const ssize_t readSize = read(input, buffer, sizeof(buffer));
        if (readSize > 0) {
            if (gzwrite(output, buffer, static_cast<unsigned int>(readSize)) != readSize) {
                ok = false;
                error = outputPath + ": gzwrite failed";
                break;
            }
            continue;
        }
        if (readSize == 0) {
            break;
        }
        if (errno == EINTR) {
            continue;
        }
        ok = false;
        error = path + ": " + std::strerror(errno);
        break;
    }

    close(input);
    if (gzclose(output) != Z_OK) {
        ok = false;
        error = outputPath + ": gzclose failed";
    }

    if (!ok) {
        unlink(outputPath.c_str());
        return false;
    }

    if (unlink(path.c_str()) != 0) {
        error = path + ": " + std::strerror(errno);
        return false;
    }
    return true;
}

bool archiveLogForPreviousBoot(const std::string& logPath, const std::string& markerPath, std::string& error)
{
    const std::string currentBoot = readBootId();
    if (currentBoot.empty()) {
        error = "cannot read current boot id";
        return false;
    }

    std::string previousBoot;
    if (readFile(markerPath, previousBoot)) {
        previousBoot = trim(previousBoot);
    }
    if (!previousBoot.empty() && previousBoot != currentBoot) {
        if (!archiveLogFile(logPath, error)) {
            return false;
        }
    }

    return writeMarker(markerPath, currentBoot, error);
}

}
