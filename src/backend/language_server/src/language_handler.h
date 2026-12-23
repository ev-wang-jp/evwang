#ifndef EVWANG_LANGUAGE_HANDLER_H
#define EVWANG_LANGUAGE_HANDLER_H

#include <string>

#include "auth/jwt.h"
#include "http/router.h"

namespace evwang {

// 独立语言学习服务：词库由本服务落库维护，学习进度 / 测试得分 / 全用户排名
// 均在本服务侧持久化。主服务（main_server）统一鉴权后把 /api/v1/language/*
// 原样转发到本服务；本服务也会自行校验 Bearer JWT 以支持直连验证。
//
// 数据库表（复用主服务自研文件引擎）：
//   users          （引擎 bootstrapSchema 自建，points 默认 0）—— 全用户排名基准
//   lang_sets      词库集合
//   lang_words     词条
//   lang_progress  用户逐词掌握状态（user_id, set_id, word）
//   lang_quiz      测试提交记录
class LanguageHandler {
public:
    // jwtSecret 为空时跳过鉴权（仅本地直连调试用），否则必须校验 Bearer token
    static void init(auth::Jwt* jwt);
    static void registerRoutes(http::Router& router);

private:
    static http::Response ping(const http::Request& req);
    static http::Response listSets(const http::Request& req);
    static http::Response reportProgress(const http::Request& req);
    static http::Response submitQuiz(const http::Request& req);
    static http::Response ranking(const http::Request& req);
    static http::Response me(const http::Request& req);
    static http::Response syncUsers(const http::Request& req);
};

}  // namespace evwang

#endif  // EVWANG_LANGUAGE_HANDLER_H