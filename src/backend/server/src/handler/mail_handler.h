#ifndef EVWANG_MAIL_HANDLER_H
#define EVWANG_MAIL_HANDLER_H

#include "http/router.h"
#include "util/guard.h"

namespace evwang {

class MailHandler {
public:
    static void registerRoutes(http::Router& router, Guard* guard);
    static http::Response send(const http::Request& req, Guard* g);
    static http::Response saveDraft(const http::Request& req, Guard* g);
    static http::Response list(const http::Request& req, Guard* g);
    static http::Response detail(const http::Request& req, Guard* g);
    static http::Response markRead(const http::Request& req, Guard* g);
    static http::Response del(const http::Request& req, Guard* g);
    static http::Response unreadCount(const http::Request& req, Guard* g);
};

}  // namespace evwang

#endif  // EVWANG_MAIL_HANDLER_H