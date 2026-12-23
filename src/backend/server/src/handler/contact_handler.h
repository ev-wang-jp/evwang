#ifndef EVWANG_CONTACT_HANDLER_H
#define EVWANG_CONTACT_HANDLER_H

#include "http/router.h"
#include "util/guard.h"

namespace evwang {

// 消息管理：公开主页「联系我们」表单提交与内部查看
class ContactHandler {
public:
    static void registerRoutes(http::Router& router, Guard* guard);
    static http::Response submit(const http::Request& req, Guard* g);  // 公开提交
    static http::Response list(const http::Request& req, Guard* g);    // 内部查看
    static http::Response detail(const http::Request& req, Guard* g);  // 详情（查看即已读）
    static http::Response markRead(const http::Request& req, Guard* g); // 标记已读
    static http::Response del(const http::Request& req, Guard* g);     // 删除
    static http::Response unreadCount(const http::Request& req, Guard* g);
};

}  // namespace evwang

#endif  // EVWANG_CONTACT_HANDLER_H