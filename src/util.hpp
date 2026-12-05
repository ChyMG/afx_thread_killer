#pragma once

#include <string>
#include <vector>

namespace afx {

std::string trim(const std::string& value);
std::string toLower(std::string value);
std::string stripInlineComment(const std::string& line);
std::string unquote(const std::string& value);
std::vector<std::string> splitList(const std::string& value);
std::string basePackage(const std::string& name);
bool allDigits(const std::string& value);
bool ensureDirectory(const std::string& path, std::string& error);
std::string dirnameOf(const std::string& path);
std::string readLink(const std::string& path);
bool readFile(const std::string& path, std::string& output);
bool fileExists(const std::string& path);
bool isChineseLocale();

}
