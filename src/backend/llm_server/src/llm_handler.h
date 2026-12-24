#ifndef EVWANG_LLM_HANDLER_H
#define EVWANG_LLM_HANDLER_H

#include <string>

#include "auth/jwt.h"
#include "http/router.h"

namespace evwang {

// 独立大模型网关服务（llm_server）：所有 AI 调用统一收口到此处。
// 密钥只存在 llm_server 侧，绝不下发客户端；前端/别的地方只调本服务。
//
// 免费/收费判断：
//   调用方在请求里带 source 标识（如 "leadapp"）。
//   - source 在免费名单里 → 免费（说明调用方已在别的子系统付过费）
//   - 否则 → 收费（暂时返回提示，后续接真实计费）
//
// 接口：
//   POST /api/v1/llm/chat    通用对话转发（请求体透传给上游模型 API）
//   GET  /api/v1/llm/models 列出可用模型
//   GET  /api/v1/llm/ping    健康检查
class LlmHandler {
public:
    static void init(auth::Jwt* jwt);
    static void registerRoutes(http::Router& router);

private:
    static http::Response ping(const http::Request& req);
    static http::Response listModels(const http::Request& req);
    static http::Response chat(const http::Request& req);
};

}  // namespace evwang

#endif  // EVWANG_LLM_HANDLER_H