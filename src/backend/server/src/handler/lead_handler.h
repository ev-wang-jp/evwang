#ifndef EVWANG_LEAD_HANDLER_H
#define EVWANG_LEAD_HANDLER_H

#include "http/router.h"
#include "util/guard.h"

namespace evwang {

// 获客查询 Agent：从抖音/快手/B站/小红书按关键词搜索视频 → 筛选时间窗 → 逐帖拉评论 → 命中意向关键词收录
// 逻辑已摘到独立 leadapp 子服务（Python FastAPI + Playwright），主服务仅保留统一鉴权 + 路径透传
// （把 /api/v1/leadgen/* 转发到 lead_target）。Authorization 头一并透传，leadapp 用同一 jwt_secret 自行校验。
class LeadHandler {
public:
    static void registerRoutes(http::Router& router, Guard* guard);
};

}  // namespace evwang

#endif  // EVWANG_LEAD_HANDLER_H