#ifndef EVWANG_USER_HANDLER_H
#define EVWANG_USER_HANDLER_H

#include "http/router.h"
#include "util/guard.h"

namespace evwang {

class UserHandler {
public:
    static void registerRoutes(http::Router& router, Guard* guard);

    static http::Response list(const http::Request& req, Guard* g);
    static http::Response basic(const http::Request& req, Guard* g);
    static http::Response detail(const http::Request& req, Guard* g);
    static http::Response createByAdmin(const http::Request& req, Guard* g);
    static http::Response grantPoints(const http::Request& req, Guard* g); // 6级超管给他人加点/扣点
    static http::Response pointsHistory(const http::Request& req, Guard* g); // 查询点数变动历史
    static http::Response update(const http::Request& req, Guard* g);
    static http::Response del(const http::Request& req, Guard* g);
    
    static http::Response setStatus(const http::Request& req, Guard* g);
    static http::Response approve(const http::Request& req, Guard* g);
    // 自助资料维护：用户名/显示名（登录已无密码，密码接口已废弃）
    static http::Response updateProfile(const http::Request& req, Guard* g);
    // 头像：上传（鉴权）/读取（公开）
    static http::Response uploadAvatar(const http::Request& req, Guard* g);
    static http::Response avatarImage(const http::Request& req, Guard* g);
};

}  // namespace evwang

#endif  // EVWANG_USER_HANDLER_H