#ifndef EVWANG_GUARD_H
#define EVWANG_GUARD_H

#include <optional>
#include <string>

#include "auth/jwt.h"
#include "config/config.h"
#include "db/engine_conn.h"
#include "http/router.h"

namespace evwang {

// 解析后的当前身份，注入到请求头，供 handler 读取
struct Actor {
    int64_t uid = 0;
    std::string account;
    std::string global_role;   // super_admin | normal
    std::string affiliation;   // internal | external
    int main_level = 2;        // 职级主级 0=外部 1~6
    int sub_rank = 1;          // 档内次档 1~3
};

class Guard {
public:
    Guard(Config* cfg, db::Conn* conn, auth::Jwt* jwt);

    // 解析 Bearer token 为 Actor；失败返回 false
    bool resolve(const http::Request& req, Actor& out);
    bool isSuperAdmin(const Actor& a) const { return a.global_role == "super_admin"; }

    // 归属检查：外部账号不可访问内部
    bool internalOnly(const Actor& a);           // 要求 internal
    bool externalAllowed(const Actor& a) const;  // external 恒被放行但不得碰内部

    // 职级判定：主级优先，主级内按次档
    int rank(const Actor& a) const;              // 折算整数 rank = main_level*10+sub_rank
    bool requireLevel(const Actor& a, int minLevel) const;  // 主级门槛
    bool requireRank(const Actor& a, int minRank) const;    // 折算门槛
    // 任命链：管理员任命 target 时校验（target 若是 5 级，必须由超管任命）
    bool canAppoint(const Actor& a, int targetLevel) const;

    db::Conn* conn() { return conn_; }
    Config* cfg() { return cfg_; }
    auth::Jwt* jwt() { return jwt_; }

private:
    Config* cfg_;
    db::Conn* conn_;
    auth::Jwt* jwt_;
};

// 便捷：写后端标准错误 JSON
http::Response guardErr(int status, int code, const std::string& msg);

}  // namespace evwang

#endif  // EVWANG_GUARD_H