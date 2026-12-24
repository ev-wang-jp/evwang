#include "llm_handler.h"

#include <cstdlib>
#include <ctime>
#include <mutex>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "auth/jwt.h"
#include "db/engine.h"
#include "http/router.h"
#include "net/http_client.h"
#include "util/log.h"

using json = nlohmann::json;

namespace evwang {

namespace {

std::mutex g_dbMutex;
auth::Jwt* g_jwt = nullptr;

// 免费来源名单：这些 source 已在别的子系统付过费，调本服务免费
// 以后可以扩展成数据库表，便于后台管理
const std::vector<std::string> kFreeSources = {
    "leadapp",   // 获客前端已在 lead_server 扣过抓取额度
};

http::Response errJson(int status, int code, const std::string& msg) {
    json j;
    j["code"] = code;
    j["message"] = msg;
    j["data"] = nullptr;
    return http::Response::json(status, j.dump());
}

http::Response okJson(const json& data) {
    json j;
    j["code"] = 0;
    j["message"] = "ok";
    j["data"] = data;
    return http::Response::ok(j.dump());
}

// 解析 Bearer JWT；无 token / 验签失败时回退为 guest
bool resolveActor(const http::Request& req, auth::JwtClaims& out) {
    out.uid = "0";
    out.account = "guest";
    if (!g_jwt) return true;
    std::string auth;
    if (!req.header("authorization", auth)) return true;
    const std::string prefix = "Bearer ";
    if (auth.size() <= prefix.size() || auth.compare(0, prefix.size(), prefix) != 0)
        return true;
    auth::JwtClaims claims;
    if (!g_jwt->verify(auth.substr(prefix.size()), claims)) return true;
    out = claims;
    return true;
}

// 判断 source 是否在免费名单
bool isFreeSource(const std::string& source) {
    for (const auto& s : kFreeSources) {
        if (s == source) return true;
    }
    return false;
}

// 上游模型配置：model 名 → {上游 URL, API Key}
struct UpstreamCfg {
    std::string url;
    std::string api_key;
};

// 从主服务拉取配置（管理员后台设置的 Key）
// 主服务地址通过环境变量 MAIN_SERVER_URL 传入，默认 http://127.0.0.1:8080
std::string fetchConfigFromMain(const std::string& key) {
    const char* mainUrl = std::getenv("MAIN_SERVER_URL");
    std::string base = mainUrl ? mainUrl : "http://127.0.0.1:8080";

    // 先调主服务内部接口拉 Key（无需鉴权）
    net::HttpResp resp = net::httpRequest(
        "GET", base + "/api/v1/internal/config?key=" + key,
        {}, "", nullptr, 3000);
    if (resp.ok && resp.status == 200) {
        try {
            auto j = json::parse(resp.body);
            if (j.contains("data") && j["data"].contains("value")) {
                std::string val = j["data"]["value"].get<std::string>();
                if (!val.empty()) return val;
            }
        } catch (...) {}
    }

    // 降级：环境变量
    if (key == "deepseek_api_key") {
        const char* v = std::getenv("DEEPSEEK_API_KEY");
        if (v) return v;
    }
    if (key == "deepseek_base_url") {
        const char* v = std::getenv("DEEPSEEK_BASE_URL");
        if (v) return v;
    }
    if (key == "openai_api_key") {
        const char* v = std::getenv("OPENAI_API_KEY");
        if (v) return v;
    }
    if (key == "openai_base_url") {
        const char* v = std::getenv("OPENAI_BASE_URL");
        if (v) return v;
    }
    return "";
}

UpstreamCfg getUpstream(const std::string& model) {
    // DeepSeek
    if (model == "deepseek-chat" || model == "deepseek" || model == "") {
        std::string url = fetchConfigFromMain("deepseek_base_url");
        if (url.empty()) url = "https://api.deepseek.com/chat/completions";
        std::string key = fetchConfigFromMain("deepseek_api_key");
        return {url, key};
    }
    // OpenAI
    if (model == "gpt-4" || model == "gpt-3.5" || model == "openai") {
        std::string url = fetchConfigFromMain("openai_base_url");
        if (url.empty()) url = "https://api.openai.com/v1/chat/completions";
        std::string key = fetchConfigFromMain("openai_api_key");
        return {url, key};
    }
    return {"", ""};
}

}  // namespace

void LlmHandler::init(auth::Jwt* jwt) {
    g_jwt = jwt;
}

http::Response LlmHandler::ping(const http::Request&) {
    return okJson({{"service", "llm_server"}, {"status", "up"}});
}

http::Response LlmHandler::listModels(const http::Request&) {
    return okJson({
        {"models", {
            {"id", "deepseek-chat"}, {"name", "DeepSeek Chat"}, {"free_sources", {"leadapp"}}
        }}
    });
}

http::Response LlmHandler::chat(const http::Request& req) {
    // 1. 鉴权
    auth::JwtClaims claims;
    resolveActor(req, claims);
    if (claims.uid.empty() || claims.uid == "0")
        return errJson(401, 401, "unauthorized: 请先登录");

    // 2. 解析请求体
    json body;
    try {
        body = json::parse(req.body.empty() ? "{}" : req.body);
    } catch (...) {
        return errJson(400, 400, "invalid json body");
    }

    std::string model = body.value("model", "deepseek-chat");
    std::string source = body.value("source", "");
    if (!body.contains("messages"))
        return errJson(400, 400, "missing 'messages' field");

    // 3. 免费/收费判断
    bool free = isFreeSource(source);
    if (!free) {
        // 非免费来源：暂时返回提示，等后续接真实计费
        return errJson(402, 402,
            "此来源未开通 AI 调用权限，请联系管理员（source=" + source + "）");
    }

    // 4. 路由到上游模型
    auto up = getUpstream(model);
    if (up.url.empty())
        return errJson(400, 400, "unknown model: " + model);
    if (up.api_key.empty())
        return errJson(500, 500, "上游模型 API Key 未配置");

    // 5. 转发到上游
    std::vector<net::Header> headers;
    headers.emplace_back("Authorization", "Bearer " + up.api_key);
    headers.emplace_back("Content-Type", "application/json");
    headers.emplace_back("Accept", "application/json");

    // 构造上游请求体：只透传 model + messages + temperature 等标准字段
    json upstreamBody = {
        {"model", model == "deepseek" ? "deepseek-chat" : model},
        {"messages", body["messages"]},
        {"temperature", body.value("temperature", 0.1)},
    };
    if (body.contains("stream")) upstreamBody["stream"] = body["stream"];

    net::HttpResp resp = net::httpRequest(
        "POST", up.url, headers, upstreamBody.dump(), nullptr, 120000);

    if (!resp.ok) {
        log::warn("llm upstream error: " + resp.error);
        return errJson(502, 502, "上游模型服务暂不可用");
    }

    // 6. 返回上游响应
    http::Response r;
    r.status = (int)resp.status;
    auto it = resp.headers.find("content-type");
    r.content_type = it != resp.headers.end() ? it->second
                                              : "application/json; charset=utf-8";
    r.body = resp.body;
    return r;
}

void LlmHandler::registerRoutes(http::Router& router) {
    router.add("GET", "/api/v1/llm/ping",
               [](const http::Request& req) { return LlmHandler::ping(req); });
    router.add("GET", "/api/v1/llm/models",
               [](const http::Request& req) { return LlmHandler::listModels(req); });
    router.add("POST", "/api/v1/llm/chat",
               [](const http::Request& req) { return LlmHandler::chat(req); });
}

}  // namespace evwang