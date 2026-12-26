#ifndef EVWANG_AUTH_HANDLER_H
#define EVWANG_AUTH_HANDLER_H

#include <memory>

#include "auth/jwt.h"
#include "config/config.h"
#include "db/engine_conn.h"
#include "http/router.h"
#include "http/server.h"

namespace evwang {

// AuthService 持有资源；handlers 无状态，通过 context 获取 db/jwt
struct AuthContext {
    Config* config;
    db::Conn* conn;
    auth::Jwt* jwt;
};

class AuthHandler {
public:
    static void registerRoutes(http::Router& router, AuthContext* ctx);

    static http::Response login(const http::Request& req, AuthContext* ctx);
    static http::Response refresh(const http::Request& req, AuthContext* ctx);
    static http::Response logout(const http::Request& req, AuthContext* ctx);
    static http::Response me(const http::Request& req, AuthContext* ctx);

private:
};

class HealthHandler {
public:
    static void registerRoutes(http::Router& router);
    static http::Response ping(const http::Request& req);
};

}  // namespace evwang

#endif  // EVWANG_AUTH_HANDLER_H