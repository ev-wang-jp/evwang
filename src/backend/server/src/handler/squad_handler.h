#ifndef EVWANG_SQUAD_HANDLER_H
#define EVWANG_SQUAD_HANDLER_H

#include "http/router.h"
#include "util/guard.h"

namespace evwang {

// 开黑大厅（对应原 LOL-GameAssistant LOUNGE）：多人组队需共享后端，故上移 evwang。
// 数据落库（MySQL），客户端经 /api/v1/squad/* 发布/加入/解散开黑房。
class SquadHandler {
public:
    static void registerRoutes(http::Router& router, Guard* guard);

    static http::Response createSquad(const http::Request& req, Guard* g); // POST
    static http::Response listSquads(const http::Request& req, Guard* g);  // GET
    static http::Response joinSquad(const http::Request& req, Guard* g);   // POST
    static http::Response leaveSquad(const http::Request& req, Guard* g);  // POST
    static http::Response members(const http::Request& req, Guard* g);     // GET
    static http::Response closeSquad(const http::Request& req, Guard* g);  // POST
};

}  // namespace evwang

#endif  // EVWANG_SQUAD_HANDLER_H