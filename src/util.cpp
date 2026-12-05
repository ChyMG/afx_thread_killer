#include "util.hpp"

#include <cctype>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <unordered_set>

#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif

namespace afx {

std::string trim(const std::string& value)
{
    size_t begin = 0;
    size_t end = value.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(value[begin]))) {
        ++begin;
    }
    while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1]))) {
        --end;
    }
    return value.substr(begin, end - begin);
}

std::string toLower(std::string value)
{
    for (char& ch : value) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return value;
}

std::string stripInlineComment(const std::string& line)
{
    bool inSingle = false;
    bool inDouble = false;
    bool escaped = false;

    for (size_t i = 0; i < line.size(); ++i) {
        const char ch = line[i];
        if (escaped) {
            escaped = false;
            continue;
        }
        if (ch == '\\' && (inSingle || inDouble)) {
            escaped = true;
            continue;
        }
        if (ch == '"' && !inSingle) {
            inDouble = !inDouble;
            continue;
        }
        if (ch == '\'' && !inDouble) {
            inSingle = !inSingle;
            continue;
        }
        if (ch == '#' && !inSingle && !inDouble) {
            return line.substr(0, i);
        }
    }
    return line;
}

std::string unquote(const std::string& value)
{
    std::string result = trim(value);
    if (result.size() < 2) {
        return result;
    }

    const char quote = result.front();
    if ((quote != '"' && quote != '\'') || result.back() != quote) {
        return result;
    }

    result = result.substr(1, result.size() - 2);
    std::string output;
    output.reserve(result.size());
    for (size_t i = 0; i < result.size(); ++i) {
        const char ch = result[i];
        if (ch == '\\' && i + 1 < result.size()) {
            const char next = result[i + 1];
            if (next == '\\' || next == '"' || next == '\'') {
                output.push_back(next);
                ++i;
                continue;
            }
            if (next == 'n') {
                output.push_back('\n');
                ++i;
                continue;
            }
            if (next == 't') {
                output.push_back('\t');
                ++i;
                continue;
            }
        }
        output.push_back(ch);
    }
    return output;
}

std::vector<std::string> splitList(const std::string& value)
{
    std::vector<std::string> result;
    std::unordered_set<std::string> seen;

    size_t begin = 0;
    while (begin <= value.size()) {
        const size_t comma = value.find(',', begin);
        const size_t end = comma == std::string::npos ? value.size() : comma;
        std::string item = trim(value.substr(begin, end - begin));
        if (!item.empty() && seen.insert(item).second) {
            result.push_back(std::move(item));
        }
        if (comma == std::string::npos) {
            break;
        }
        begin = comma + 1;
    }
    return result;
}

std::string basePackage(const std::string& name)
{
    const size_t colon = name.find(':');
    if (colon == std::string::npos) {
        return name;
    }
    return name.substr(0, colon);
}

bool allDigits(const std::string& value)
{
    if (value.empty()) {
        return false;
    }
    for (char ch : value) {
        if (!std::isdigit(static_cast<unsigned char>(ch))) {
            return false;
        }
    }
    return true;
}


bool ensureDirectory(const std::string& path, std::string& error)
{
    if (path.empty()) {
        return true;
    }

    std::string current;
    size_t position = 0;
    if (path[0] == '/') {
        current = "/";
        position = 1;
    }

    while (position <= path.size()) {
        const size_t slash = path.find('/', position);
        const size_t end = slash == std::string::npos ? path.size() : slash;
        const std::string part = path.substr(position, end - position);
        if (!part.empty()) {
            if (current.empty() || current.back() != '/') {
                current += '/';
            }
            current += part;
            if (mkdir(current.c_str(), 0755) != 0 && errno != EEXIST) {
                error = current + ": " + std::strerror(errno);
                return false;
            }
        }
        if (slash == std::string::npos) {
            break;
        }
        position = slash + 1;
    }
    return true;
}

std::string dirnameOf(const std::string& path)
{
    const size_t slash = path.find_last_of('/');
    if (slash == std::string::npos) {
        return ".";
    }
    if (slash == 0) {
        return "/";
    }
    return path.substr(0, slash);
}

std::string readLink(const std::string& path)
{
    char buffer[4096] = {};
    const ssize_t length = readlink(path.c_str(), buffer, sizeof(buffer) - 1);
    if (length <= 0) {
        return {};
    }
    return std::string(buffer, static_cast<size_t>(length));
}

bool readFile(const std::string& path, std::string& output)
{
    const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }

    output.clear();
    char buffer[4096];
    for (;;) {
        const ssize_t readSize = read(fd, buffer, sizeof(buffer));
        if (readSize > 0) {
            output.append(buffer, static_cast<size_t>(readSize));
            continue;
        }
        if (readSize == 0) {
            break;
        }
        if (errno == EINTR) {
            continue;
        }
        close(fd);
        return false;
    }
    close(fd);
    return true;
}

bool fileExists(const std::string& path)
{
    return access(path.c_str(), F_OK) == 0;
}

bool isChineseLocale()
{
#ifdef __ANDROID__
    char value[PROP_VALUE_MAX] = {};
    const char* keys[] = {"persist.sys.locale", "ro.product.locale"};
    for (const char* key : keys) {
        value[0] = '\0';
        __system_property_get(key, value);
        const std::string locale = toLower(value);
        if (locale.find("zh-cn") != std::string::npos ||
            locale.find("zh_cn") != std::string::npos) {
            return true;
        }
    }
#endif
    return false;
}

}
