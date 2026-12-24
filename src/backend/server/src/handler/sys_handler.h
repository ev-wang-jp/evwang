#ifndef EVWANG_SYS_HANDLER_H
#define EVWANG_SYS_HANDLER_H

#include "http/router.h"
#include "util/guard.h"

namespace evwang {

// 系统监控：只对 5/6 级（CEO/董事长）可见
class SysHandler {
public:
    static void registerRoutes(http::Router& router, Guard* guard);
    static http::Response stats(const http::Request& req, Guard* g);
    // 短信：发送验证码（sandbox 打桩）
    static http::Response smsSend(const http::Request& req, Guard* g);
};

// 服务控制：4/5/6 可上传文件注册为 Linux 服务，可启停、审批
class ServiceHandler {
public:
    static void registerRoutes(http::Router& router, Guard* guard);
    static http::Response create(const http::Request& req, Guard* g);
    static http::Response list(const http::Request& req, Guard* g);
    static http::Response approve(const http::Request& req, Guard* g);
    static http::Response start(const http::Request& req, Guard* g);
    static http::Response stop(const http::Request& req, Guard* g);
    static http::Response remove(const http::Request& req, Guard* g);
    static http::Response systemServices(const http::Request& req, Guard* g);
    static http::Response replace(const http::Request& req, Guard* g);
    // main_server 启动时自动拉起所有已批准的守护进程（服务器重启后自动恢复）
    static void bootRecovery(db::Conn& conn, const Config& cfg);
};

}  // namespace evwang

#endif  // EVWANG_SYS_HANDLER_H