#include "handler/llm_handler.h"

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "config/config.h"
#include "net/http_client.h"
#include "util/guard.h"
#include "util/log.h"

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

http::Response forwardToLlm(const http::Request& req, Guard* g) {
    const std::string& target = g->cfg()->http.llm_target;
    if (target.empty()) {
        log::warn("llm service not configured (llm_target empty)");
        return errJson(502, 502, "AI 服务暂不可用，请稍后重试");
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
                                        req.body, nullptr, 120000);
    if (!up.ok) {
        log::warn("llm service unreachable: " + up.error);
        return errJson(502, 502, "AI 服务暂不可用，请稍后重试");
    }
    if (up.status >= 400)
        return http::Response::json((int)up.status, up.body);

    http::Response r;
    r.status = (int)up.status;
    auto it = up.headers.find("content-type");
    r.content_type = it != up.headers.end() ? it->second
                                            : "application/json; charset=utf-8";
    r.body = up.body;
    return r;
}

}  // namespace

void LlmHandler::registerRoutes(http::Router& router, Guard* guard) {
    auto forward = [guard](const http::Request& req) -> http::Response {
        return forwardToLlm(req, guard);
    };
    router.add("GET", "/api/v1/llm", forward);
    router.add("POST", "/api/v1/llm", forward);
}

}  // namespace evwang