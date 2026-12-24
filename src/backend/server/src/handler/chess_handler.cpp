#include "handler/chess_handler.h"
#include "net/http_client.h"
#include "util/guard.h"
#include "util/log.h"
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

using json = nlohmann::json;

namespace evwang {

namespace {

http::Response errJson(int status, int code, const std::string& msg) {
    json j;
    j["code"] = code;
    j["message"] = msg;
    j["data"] = nullptr;
    return http::Response::json(status, j.dump());
}

http::Response forwardToChess(const http::Request& req, Guard* g) {
    const std::string& target = g->cfg()->http.chess_target;
    if (target.empty()) {
        log::warn("chess service not configured (chess_target empty)");
        return errJson(502, 502, "五子棋服务暂不可用，请稍后重试");
    }

    std::vector<net::Header> headers;
    for (auto& kv : req.headers) {
        if (kv.first == "host") continue;
        if (kv.first == "content-length") continue;
        headers.emplace_back(kv.first, kv.second);
    }
    if (!req.body.empty())
        headers.emplace_back("Content-Length", std::to_string(req.body.size()));

    net::HttpResp up = net::httpRequest(req.method, target + req.path, headers,
                                        req.body, nullptr, 30000);
    if (!up.ok) {
        log::warn("chess service unreachable: " + up.error);
        return errJson(502, 502, "五子棋服务暂不可用，请稍后重试");
    }

    http::Response r;
    r.status = (int)up.status;
    auto it = up.headers.find("content-type");
    r.content_type = it != up.headers.end() ? it->second
                                            : "application/json; charset=utf-8";
    r.body = up.body;
    return r;
}

}  // namespace

void ChessHandler::registerRoutes(http::Router& router, Guard* guard) {
    auto forward = [guard](const http::Request& req) -> http::Response {
        return forwardToChess(req, guard);
    };
    router.add("POST", "/api/v1/chess/new", forward);
    router.add("POST", "/api/v1/chess/move", forward);
    router.add("GET", "/api/v1/chess/state", forward);
}

}  // namespace evwang