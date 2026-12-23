#ifndef EVWANG_LEAD_HANDLER_H
#define EVWANG_LEAD_HANDLER_H

#include "http/router.h"
#include "util/guard.h"

namespace evwang {

// 获客查询 Agent：从抖音/快手/B站/小红书按关键词搜索视频 → 筛选时间窗 → 逐帖拉评论 → 命中意向关键词收录
// 权限：1 级及以上可创建/查询；4 级及以上可删除
class LeadHandler {
public:
    static void registerRoutes(http::Router& router, Guard* guard);

    // 创建获客任务（关键词 + 平台 + 时间窗 + 命中词）
    static http::Response createTask(const http::Request& req, Guard* g);
    // 任务列表（含进度摘要）
    static http::Response listTasks(const http::Request& req, Guard* g);
    // 任务详情（含命中评论列表）
    static http::Response taskDetail(const http::Request& req, Guard* g);
    // 删除任务
    static http::Response deleteTask(const http::Request& req, Guard* g);
};

}  // namespace evwang

#endif  // EVWANG_LEAD_HANDLER_H