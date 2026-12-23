#include "http/request.h"

namespace evwang::http {

bool Request::header(const std::string& name, std::string& out) const {
    auto it = headers.find(name);
    if (it == headers.end()) return false;
    out = it->second;
    return true;
}

std::string Request::queryValue(const std::string& key) const {
    auto it = query.find(key);
    if (it == query.end()) return "";
    return it->second;
}

}  // namespace evwang::http