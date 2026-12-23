#include "handler/assistant_handler.h"

#include <ctime>
#include <string>

#include <nlohmann/json.hpp>

#include "net/http_client.h"
#include "util/log.h"
#include "util/string.h"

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

http::Response okJson(const json& data) {
    json j;
    j["code"] = 0;
    j["message"] = "ok";
    j["data"] = data;
    return http::Response::ok(j.dump());
}

// 按名称取供应商配置；base_url 为空表示未配置
const AiProviderConfig* pickProvider(const Config* cfg, const std::string& name) {
    if (name == "openai") return &cfg->assistant.openai;
    if (name == "deepseek") return &cfg->assistant.deepseek;
    if (name == "doubao") return &cfg->assistant.doubao;
    return nullptr;
}

}  // namespace

void AssistantHandler::registerRoutes(http::Router& router, Guard* guard) {
    router.add("GET", "/api/v1/assistant/providers",
               [guard](const http::Request& req) { return providers(req, guard); });
    router.add("POST", "/api/v1/assistant/ai/chat",
               [guard](const http::Request& req) { return aiChat(req, guard); });
    router.add("GET", "/api/v1/assistant/ping",
               [guard](const http::Request& req) { return ping(req, guard); });
    router.add("GET", "/api/v1/assistant/stock/quote",
               [guard](const http::Request& req) { return stockQuote(req, guard); });
    router.add("GET", "/api/v1/assistant/stock/list",
               [guard](const http::Request& req) { return stockList(req, guard); });
}

http::Response AssistantHandler::ping(const http::Request& req, Guard* g) {
    json data;
    data["service"] = "assistant";
    data["status"] = "ok";
    data["time"] = static_cast<long long>(std::time(nullptr));
    return okJson(data);
}

http::Response AssistantHandler::providers(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");

    const Config* cfg = g->cfg();
    json arr = json::array();
    auto add = [&](const std::string& name, const AiProviderConfig& p) {
        if (p.base_url.empty()) return;
        json it;
        it["name"] = name;
        it["model"] = p.model.empty() ? "default" : p.model;
        arr.push_back(it);
    };
    add("openai", cfg->assistant.openai);
    add("deepseek", cfg->assistant.deepseek);
    add("doubao", cfg->assistant.doubao);
    return okJson(arr);
}

http::Response AssistantHandler::aiChat(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");

    json body;
    try {
        body = json::parse(req.body);
    } catch (...) {
        return errJson(400, 400, "invalid json");
    }
    std::string providerName = body.value("provider", "");
    const AiProviderConfig* p = pickProvider(g->cfg(), providerName);
    if (!p || p->base_url.empty())
        return errJson(400, 400, "provider not configured");

    json messages = body.value("messages", json::array());
    if (!messages.is_array() || messages.empty())
        return errJson(400, 400, "messages required");

    bool stream = body.value("stream", true);

    // 组装上游请求体（模型可被请求覆盖；默认用配置）
    json upstream;
    upstream["model"] = body.value("model", p->model.empty() ? "default" : p->model);
    upstream["messages"] = messages;
    upstream["stream"] = stream;
    if (body.contains("temperature"))
        upstream["temperature"] = body["temperature"];

    std::string upBody = upstream.dump();
    std::vector<net::Header> headers;
    headers.emplace_back("Authorization", "Bearer " + p->api_key);
    headers.emplace_back("Content-Type", "application/json");
    std::string upUrl = (str::endsWith(p->base_url, "/")
                             ? p->base_url.substr(0, p->base_url.size() - 1)
                             : p->base_url) + "/chat/completions";

    const std::string provider = providerName;
    const std::string ukey = p->api_key;
    const std::string umessages = upBody;
    const bool isStream = stream;

    http::Response res;
    res.content_type = isStream ? "text/event-stream; charset=utf-8"
                                : "application/json; charset=utf-8";
    res.status = 200;

    if (isStream) {
        // 流式：解锁后转发上游 SSE 到客户端；连接失败/上游无响应时回一个结束事件。
        res.stream = true;
        res.stream_fn = [provider, upUrl, ukey, umessages](
                            http::StreamWriter& w) {
            net::HttpResp up = net::httpRequest(
                "POST", upUrl,
                {{"Authorization", "Bearer " + ukey},
                 {"Content-Type", "application/json"}},
                umessages,
                [&w](const char* d, size_t n) { return w.write(std::string(d, n)); },
                120000);
            if (!up.ok) {
                json ev;
                ev["choices"] = json::array({json{{"delta", json{{"content",
                                                     "[代理错误] " + up.error}},
                                                    {"finish_reason", "stop"}}}});
                ev["provider"] = provider;
                w.write("data: " + ev.dump() + "\n\n");
                w.write("data: [DONE]\n\n");
            }
        };
        return res;
    }

    // 整包（非流式）：缓冲后直接回上游 JSON
    net::HttpResp up = net::httpRequest("POST", upUrl, headers, umessages, nullptr,
                                        120000);
    if (!up.ok) return errJson(502, 502, "upstream error: " + up.error);
    if (up.status >= 400)
        return http::Response::json((int)up.status, up.body);
    res.body = up.body;
    return res;
}

namespace {

// 转发到独立股票服务（跨服务网关）：股票逻辑已摘出到 stock_server，
// 主服务只保留统一鉴权入口与路径透传，桌面端/前端无需感知地址变化。
http::Response forwardToStock(const http::Request& req, Guard* g) {
    const std::string& target = g->cfg()->http.stock_target;
    if (target.empty()) return errJson(502, 502, "stock service not configured");

    // req.path 含 query，直接拼接即可原样转发
    net::HttpResp up = net::httpRequest("GET", target + req.path, {}, "", nullptr,
                                        15000);
    if (!up.ok) return errJson(502, 502, "stock service unreachable: " + up.error);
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

http::Response AssistantHandler::stockQuote(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    return forwardToStock(req, g);
}

http::Response AssistantHandler::stockList(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    return forwardToStock(req, g);
}

}  // namespace evwang