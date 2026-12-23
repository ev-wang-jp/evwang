#ifndef EVWANG_ASSISTANT_HANDLER_H
#define EVWANG_ASSISTANT_HANDLER_H

#include "http/router.h"
#include "util/guard.h"

namespace evwang {

// assistant 桌面端后端适配：AI 代理（隐藏服务端 key + 流式转发）、后续行情/战绩等。
// 所有接口挂在 /api/v1/assistant/*，鉴权解析经 Bearer token。
class AssistantHandler {
public:
    static void registerRoutes(http::Router& router, Guard* guard);

    // GET  /api/v1/assistant/providers  → 可用 AI 供应商及默认模型（不含 key）
    static http::Response providers(const http::Request& req, Guard* g);

    // POST /api/v1/assistant/ai/chat    → 转发到所选供应商（SSE 流式 / 整包）
    static http::Response aiChat(const http::Request& req, Guard* g);

    // GET  /api/v1/assistant/ping       → 连通性自检
    static http::Response ping(const http::Request& req, Guard* g);

    // GET  /api/v1/assistant/stock/quote → 统一鉴权后转发到独立 stock_server（原行情逻辑已摘出）
    static http::Response stockQuote(const http::Request& req, Guard* g);

    // GET  /api/v1/assistant/stock/list  → 统一鉴权后转发到独立 stock_server（原行情逻辑已摘出）
    static http::Response stockList(const http::Request& req, Guard* g);
};

}  // namespace evwang

#endif  // EVWANG_ASSISTANT_HANDLER_H