#ifndef EVWANG_LEAD_HANDLER_H
#define EVWANG_LEAD_HANDLER_H

#include <string>

#include "auth/jwt.h"
#include "http/router.h"

namespace evwang {

// 独立获客用量服务（lead_server）：只负责「用量控制」，不涉及任何获客爬虫业务。
// 每个账号首次免费，之后每次抓取扣减额度；额度不足时拒绝。
// 主服务（main_server）把 /api/v1/leadgen/* 原样转发到本服务；
// 本服务按需解析 Bearer JWT：登录用户解析出真实身份（uid + account），匿名按 guest 放行。
//
// 数据库表（复用主服务自研文件引擎，独立数据目录 <root>/db/lead）：
//   users            （引擎 bootstrapSchema 自建，points 默认 0）
//   lead_quota       用量账本（user_id, account, used_count, quota_limit, last_at）
//
// 接口：
//   GET  /api/v1/leadgen/quota        查询当前账号用量（已用次数 / 剩余额度）
//   POST /api/v1/leadgen/quota/consume  扣减一次用量（首次免费，后续每次扣 1）
class LeadHandler {
public:
    // jwtSecret 为空时跳过鉴权（仅本地直连调试用），否则必须校验 Bearer token
    static void init(auth::Jwt* jwt);
    static void registerRoutes(http::Router& router);

private:
    static http::Response ping(const http::Request& req);
    static http::Response quotaInfo(const http::Request& req);
    static http::Response consumeQuota(const http::Request& req);
};

}  // namespace evwang

#endif  // EVWANG_LEAD_HANDLER_H