#ifndef EVWANG_STRING_H
#define EVWANG_STRING_H

#include <string>
#include <vector>

namespace evwang::str {

std::string trim(const std::string& s);
std::string toLower(const std::string& s);
std::vector<std::string> split(const std::string& s, char delim);
bool startsWith(const std::string& s, const std::string& prefix);
bool endsWith(const std::string& s, const std::string& suffix);
std::string toHex(const unsigned char* data, size_t len);
std::string urlDecode(const std::string& s);

}  // namespace evwang::str

#endif  // EVWANG_STRING_H