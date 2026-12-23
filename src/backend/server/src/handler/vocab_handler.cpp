#include "handler/vocab_handler.h"

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "net/http_client.h"
#include "util/guard.h"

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

// 转发到独立语言服务（language_server）：词库 / 学习进度 / 测试得分 / 全用户排名
// 逻辑已摘出到 language_server，主服务只保留统一鉴权入口与路径透传，桌面端/前端
// 无需感知地址变化。Authorization 头一并透传，language_server 用同一 jwt_secret
// 自行校验（支持直连验证）。
http::Response forwardToLanguage(const http::Request& req, Guard* g) {
    const std::string& target = g->cfg()->http.language_target;
    if (target.empty()) return errJson(502, 502, "language service not configured");

    std::vector<net::Header> headers;
    for (auto& kv : req.headers) {
        if (kv.first == "host") continue;
        if (kv.first == "content-length") continue;
        headers.emplace_back(kv.first, kv.second);
    }
    if (!req.body.empty())
        headers.emplace_back("Content-Length", std::to_string(req.body.size()));

    // req.path 含 query，直接拼接即可原样转发
    net::HttpResp up = net::httpRequest(req.method, target + req.path, headers,
                                        req.body, nullptr, 30000);
    if (!up.ok)
        return errJson(502, 502, "language service unreachable: " + up.error);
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

void VocabHandler::registerRoutes(http::Router& router, Guard* guard) {
    // 内部接口（如 /internal/sync-users）只允许在 language_server 所在主机直连调用，
    // 不对外透传：主服务侧直接 404（最长前缀路由优先于下面的 catch-all）。
    auto blockInternal = [](const http::Request&) -> http::Response {
        return errJson(404, 404, "not found");
    };
    for (const char* m : {"GET", "POST", "PUT", "DELETE"})
        router.add(m, "/api/v1/language/internal", blockInternal);

    // 前缀匹配：所有 /api/v1/language/* 统一鉴权后转发到 language_server
    auto guardAndForward = [guard](const http::Request& req) -> http::Response {
        Actor actor;
        if (!guard->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
        return forwardToLanguage(req, guard);
    };
    router.add("GET", "/api/v1/language", guardAndForward);
    router.add("POST", "/api/v1/language", guardAndForward);
    router.add("PUT", "/api/v1/language", guardAndForward);
    router.add("DELETE", "/api/v1/language", guardAndForward);
}

}  // namespace evwang