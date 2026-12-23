#include "http/response.h"

namespace evwang::http {

std::string Response::serialize() const {
    static const char* reason = "OK";
    std::string head = "HTTP/1.1 " + std::to_string(status) + " " + reason + "\r\n";
    if (content_type.find("multipart") == std::string::npos) {
        head += "Content-Type: " + content_type + "\r\n";
    }
    head += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    head += keep_alive ? "Connection: keep-alive\r\n" : "Connection: close\r\n";
    head += "Access-Control-Allow-Origin: same-origin\r\n";
    head += "Access-Control-Allow-Headers: Authorization, Content-Type\r\n";
    for (auto& kv : extra_headers)
        head += kv.first + ": " + kv.second + "\r\n";
    head += "Cache-Control: no-store\r\n\r\n";
    return head + body;
}

Response Response::json(int status, const std::string& jsonBody) {
    Response r;
    r.status = status;
    r.body = jsonBody;
    return r;
}

Response Response::ok(const std::string& jsonBody) { return json(200, jsonBody); }
Response Response::badRequest(const std::string& msg) { return json(400, msg); }
Response Response::unauthorized(const std::string& msg) { return json(401, msg); }
Response Response::forbidden(const std::string& msg) { return json(403, msg); }
Response Response::notFound(const std::string& msg) { return json(404, msg); }
Response Response::conflict(const std::string& msg) { return json(409, msg); }
Response Response::serverError(const std::string& msg) { return json(500, msg); }

}  // namespace evwang::http