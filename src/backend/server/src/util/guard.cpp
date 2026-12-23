#include "util/guard.h"

#include <nlohmann/json.hpp>

#include "db/db_util.h"
#include "repository/user_repo.h"
#include "util/string.h"

namespace evwang {

static const char* kBearer = "Bearer ";

Guard::Guard(Config* cfg, db::Conn* conn, auth::Jwt* jwt)
    : cfg_(cfg), conn_(conn), jwt_(jwt) {}

http::Response guardErr(int status, int code, const std::string& msg) {
    nlohmann::json j;
    j["code"] = code;
    j["message"] = msg;
    j["data"] = nullptr;
    return http::Response::json(status, j.dump());
}

bool Guard::resolve(const http::Request& req, Actor& out) {
    std::string auth;
    if (!req.header("authorization", auth)) return false;
    if (!str::startsWith(auth, kBearer)) return false;
    std::string tok = auth.substr(strlen(kBearer));
    auth::JwtClaims claims;
    if (!jwt_->verify(tok, claims)) return false;
    out.uid = std::stoll(claims.uid);
    // 身份与权限字段一律以数据库为准：JWT 仅用于身份校验，
    // 角色/归属/职级在库中变更后无需重新登录即可立即生效
    UserRepo repo(*conn_);
    auto u = repo.findById(out.uid);
    if (!u.has_value()) return false;
    out.account = u->account;
    out.global_role = u->global_role;
    out.affiliation = u->affiliation;
    out.main_level = u->main_level;
    out.sub_rank = u->sub_rank;
    return true;
}

bool Guard::internalOnly(const Actor& a) {
    return a.affiliation == "internal";
}

bool Guard::externalAllowed(const Actor& a) const {
    return a.affiliation == "external";
}

int Guard::rank(const Actor& a) const {
    return a.main_level * 10 + a.sub_rank;
}

bool Guard::requireLevel(const Actor& a, int minLevel) const {
    if (isSuperAdmin(a)) return true;            // 超管恒通过
    return a.main_level >= minLevel;
}

bool Guard::requireRank(const Actor& a, int minRank) const {
    if (isSuperAdmin(a)) return true;
    return rank(a) >= minRank;
}

bool Guard::canAppoint(const Actor& a, int targetLevel) const {
    if (isSuperAdmin(a)) return true;            // 6 可任命任何人（含 5）
    // 非超管想要任命 5 级 -> 禁止（5 只能由 6 任命）
    if (targetLevel == 5) return false;
    // 只能任命低于自己主级的人
    if (a.main_level > 5) return false;          // 无合法主级>5 非超管
    if (targetLevel >= a.main_level) return false;
    return true;
}

}  // namespace evwang