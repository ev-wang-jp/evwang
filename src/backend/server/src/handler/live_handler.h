#ifndef EVWANG_LIVE_HANDLER_H
#define EVWANG_LIVE_HANDLER_H

#include "http/router.h"
#include "util/guard.h"

namespace evwang {

// 聊天 + 视频会议（依赖已存在 /api/v1/assistant/*；此组为 /api/v1/chat/* 与 /api/v1/meeting/*）。
// 数据全部落库（MySQL），单 JS API 客户端经此处读写，取代原本地直连后端。
class LiveHandler {
public:
    static void registerRoutes(http::Router& router, Guard* guard);

    // ---- 聊天：channels / groups / friends / direct / history / messages ----
    static http::Response channels(const http::Request& req, Guard* g);
    static http::Response createGroup(const http::Request& req, Guard* g);
    static http::Response friends(const http::Request& req, Guard* g);
    static http::Response openDirect(const http::Request& req, Guard* g);
    static http::Response history(const http::Request& req, Guard* g);
    static http::Response sendMessage(const http::Request& req, Guard* g);

    // ---- 会议：rooms / room / leave / close / rename ----
    static http::Response rooms(const http::Request& req, Guard* g);
    static http::Response createRoom(const http::Request& req, Guard* g);
    static http::Response enterRoom(const http::Request& req, Guard* g);
    static http::Response leaveRoom(const http::Request& req, Guard* g);
    static http::Response closeRoom(const http::Request& req, Guard* g);
    static http::Response renameRoom(const http::Request& req, Guard* g);
};

}  // namespace evwang

#endif  // EVWANG_LIVE_HANDLER_H