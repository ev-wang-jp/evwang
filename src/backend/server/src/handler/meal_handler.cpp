#include "handler/meal_handler.h"

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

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

// 转发到独立餐品服务（meal_server）：菜品列表 / 上传 / 点击计数
// 逻辑已摘出到 meal_server，主服务只保留统一鉴权入口与路径透传，前端/桌面端
// 无需感知地址变化。Authorization 头一并透传，meal_server 用同一 jwt_secret
// 自行校验（支持直连验证）。
http::Response forwardToMeal(const http::Request& req, Guard* g) {
    const std::string& target = g->cfg()->http.meal_target;
    if (target.empty()) {
        log::warn("meal service not configured (meal_target empty)");
        return errJson(502, 502, "餐品服务暂不可用，请稍后重试");
    }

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
    if (!up.ok) {
        log::warn("meal service unreachable: " + up.error);
        return errJson(502, 502, "餐品服务暂不可用，请稍后重试");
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

void MealHandler::registerRoutes(http::Router& router, Guard* guard) {
    // 前缀匹配：/api/v1/meal/* 作为三方服务对外开放，无需登录即可访问；
    // 登录用户的 Authorization 头原样透传，由 meal_server 自行解析身份。
    auto forward = [guard](const http::Request& req) -> http::Response {
        return forwardToMeal(req, guard);
    };
    router.add("GET", "/api/v1/meal", forward);
    router.add("POST", "/api/v1/meal", forward);
    router.add("PUT", "/api/v1/meal", forward);
    router.add("DELETE", "/api/v1/meal", forward);
    // 餐品静态资源（菜品图片/食材图标等）也由 meal_server 提供，主服务代为转发
    router.add("GET", "/meal-static", forward);
}

}  // namespace evwang