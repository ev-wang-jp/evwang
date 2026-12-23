#ifndef EVWANG_HTTP_REQUEST_H
#define EVWANG_HTTP_REQUEST_H

#include <map>
#include <string>

namespace evwang::http {

struct Request {
    std::string method;      // GET/POST/PUT/DELETE
    std::string path;        // 原始路径（含 query）
    std::string pathOnly;    // 去 query
    std::map<std::string, std::string> query;   // url-decoded
    std::map<std::string, std::string> headers; // 键小写
    std::string body;

    bool header(const std::string& name, std::string& out) const;
    std::string queryValue(const std::string& key) const;
};

}  // namespace evwang::http

#endif  // EVWANG_HTTP_REQUEST_H