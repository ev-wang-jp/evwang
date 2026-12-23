#ifndef EVWANG_VOCAB_HANDLER_H
#define EVWANG_VOCAB_HANDLER_H

#include "http/router.h"
#include "util/guard.h"

namespace evwang {

// 语言学习入口：词库 / 进度 / 测试 / 排名逻辑已摘到独立 language_server，
// 主服务仅保留统一鉴权 + 路径透传（把 /api/v1/language/* 转发到 language_target）。
class VocabHandler {
public:
    static void registerRoutes(http::Router& router, Guard* guard);
};

}  // namespace evwang

#endif  // EVWANG_VOCAB_HANDLER_H