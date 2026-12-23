#ifndef EVWANG_NET_HANDLER_H
#define EVWANG_NET_HANDLER_H

#include "http/router.h"
#include "util/guard.h"

namespace evwang {

// 网络网关管理：仅超管。
//  - 监听站点（network_sites）：主服务自身多站点监听（静态托管/反向代理）。
//  - 系统防火墙端口（firewall_ports）：子服务在自身绑定的端口，由这里在系统防火墙
//    中放行/关闭，从而控制对外的网络入口（例如子服务绑定 8015，管理员在此开启 8015）。
class NetHandler {
public:
    static void registerRoutes(http::Router& router, Guard* guard);
    static http::Response list(const http::Request& req, Guard* g);
    static http::Response create(const http::Request& req, Guard* g);
    static http::Response update(const http::Request& req, Guard* g);
    static http::Response remove(const http::Request& req, Guard* g);
    static http::Response status(const http::Request& req, Guard* g);
    // 防火墙端口
    static http::Response fwList(const http::Request& req, Guard* g);
    static http::Response fwOpen(const http::Request& req, Guard* g);
    static http::Response fwToggle(const http::Request& req, Guard* g);
    static http::Response fwRemove(const http::Request& req, Guard* g);
    static http::Response fwStatus(const http::Request& req, Guard* g);
};

}  // namespace evwang

#endif  // EVWANG_NET_HANDLER_H