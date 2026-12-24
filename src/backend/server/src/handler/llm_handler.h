#ifndef EVWANG_LLM_HANDLER_H
#define EVWANG_LLM_HANDLER_H

#include "http/router.h"

namespace evwang {

class Guard;

// 独立大模型网关服务（llm_server）主服务侧透传层。
// 把 /api/v1/llm/* 原样转发到 llm_target（默认 http://127.0.0.1:8004）。
// Authorization 头一并透传，llm_server 用同一 jwt_secret 自行校验。
class LlmHandler {
public:
    static void registerRoutes(http::Router& router, Guard* guard);
};

}  // namespace evwang

#endif  // EVWANG_LLM_HANDLER_H