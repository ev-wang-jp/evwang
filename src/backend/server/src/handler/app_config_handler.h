#ifndef EVWANG_APP_CONFIG_HANDLER_H
#define EVWANG_APP_CONFIG_HANDLER_H

#include "http/router.h"

namespace evwang {

class Guard;

// 应用配置管理（管理员后台「权限设置」tab）
// 存所有第三方服务的 API Key：阿里云短信、DeepSeek、OpenAI 等
// 只有 4 级及以上管理员可读写；llm_server / lead_server 启动时从此处拉取 Key
class AppConfigHandler {
public:
    static void registerRoutes(http::Router& router, Guard* guard);

private:
    static http::Response list(const http::Request& req, Guard* g);
    static http::Response update(const http::Request& req, Guard* g);
    static http::Response internalGet(const http::Request& req);  // 内部服务拉 Key（无需鉴权）
};

}  // namespace evwang

#endif  // EVWANG_APP_CONFIG_HANDLER_H