#include "db/db_util.h"

#include <cstdlib>
#include <string>

namespace evwang::db {

std::string escape(MYSQL*, const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
            case '\'':  out += "''";  break;  // 双写引号，自研 tokenizer 可还原
            case '\\':  out += "\\\\"; break;
            case '\n':  out += "\\n";  break;
            case '\r':  out += "\\r";  break;
            case '\t':  out += "\\t";  break;
            case '\0':  out += "\\0";  break;
            case 0x1a:  out += "\\Z";  break;  // SUB
            default:    out += c;      break;
        }
    }
    return out;
}

std::string quoteInt(const std::string& s) {
    char* end = nullptr;
    long long v = std::strtoll(s.c_str(), &end, 10);
    if (end == s.c_str() || *end != '\0') return "'0'";  // 非法则不匹配
    return std::to_string(v);
}

}  // namespace evwang::db