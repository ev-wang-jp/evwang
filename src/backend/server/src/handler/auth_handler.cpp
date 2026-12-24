#include "handler/auth_handler.h"

#include <chrono>
#include <cstdlib>
#include <random>
#include <nlohmann/json.hpp>

#include "auth/jwt.h"
#include "db/db_util.h"
#include "repository/token_repo.h"
#include "repository/user_repo.h"
#include "service/sms_service.h"
#include "util/log.h"
#include "util/string.h"
#include "util/time.h"

using json = nlohmann::json;

namespace evwang {

namespace {
// 统一错误响应
http::Response errJson(int status, int code, const std::string& msg) {
    json j;
    j["code"] = code;
    j["message"] = msg;
    j["data"] = nullptr;
    return http::Response::json(status, j.dump());
}

std::string bearerToken(const http::Request& req) {
    std::string auth;
    if (!req.header("authorization", auth)) return "";
    const std::string prefix = "Bearer ";
    if (str::startsWith(auth, prefix)) return auth.substr(prefix.size());
    return "";
}

// 鉴权辅助：解析并校验 Bearer token；成功填充 claims 返回 true
bool authenticateRequest(const http::Request& req, AuthContext* ctx,
                         auth::JwtClaims& claims) {
    std::string tok = bearerToken(req);
    if (tok.empty()) return false;
    return ctx->jwt->verify(tok, claims);
}

json userJson(const UserRecord& u) {
    json j;
    j["id"] = u.id;
    j["account"] = u.account;
    j["display_name"] = u.display_name;
    j["email"] = u.email;
    j["phone"] = u.phone;
    j["global_role"] = u.global_role;
    j["affiliation"] = u.affiliation;
    j["main_level"] = u.main_level;
    j["sub_rank"] = u.sub_rank;
    j["points"] = u.points;
    j["appointed_by"] = u.appointed_by;
    j["status"] = u.status;
    j["created_at"] = u.created_at;
    j["avatar"] = u.avatar;
    return j;
}

// 内部人员登录奖励：首次登录发 1000 初始点数，之后每个自然日首次登录发 100。
// 外部人员不发放。返回本次发放点数（0 = 当天已发过或非内部人员）。
int64_t grantLoginBonus(db::Conn& conn, const UserRecord& u) {
    if (u.affiliation != "internal") return 0;
    // 取自然日（UTC 字符串前 10 位 YYYY-MM-DD）
    std::string today = time_util::nowUtc().substr(0, 10);

    std::string lastDate;
    {
        std::vector<db::Row> rows;
        std::string sql = "SELECT last_bonus_date FROM users WHERE id=" + std::to_string(u.id);
        if (conn.query(sql, rows) && !rows.empty() && !rows[0].values.empty())
            lastDate = rows[0].values[0];
    }

    int64_t bonus = 0;
    std::string kind;
    if (lastDate.empty()) {
        bonus = 1000;      // 初始点数
        kind = "initial";
    } else if (lastDate != today) {
        bonus = 100;        // 每日登录
        kind = "daily";
    } else {
        return 0;           // 今天已发过
    }

    UserRepo users(conn);
    if (!users.addPoints(u.id, bonus)) {
        log::error("login bonus addPoints failed for user " + u.account);
        return 0;
    }
    // 记录本次发放日期（同一天内重复登录不再发）
    std::string upd = "UPDATE users SET last_bonus_date='" + today + "' WHERE id=" + std::to_string(u.id);
    if (conn.exec(upd) < 0) {
        log::error("login bonus set date failed: " + conn.err());
    }
    log::info("login bonus: " + u.account + " +" + std::to_string(bonus) + " (" + kind + ")");
    return bonus;
}
}  // namespace

void AuthHandler::registerRoutes(http::Router& router, AuthContext* ctx) {
    router.add("POST", "/api/v1/auth/login",
               [ctx](const http::Request& req) { return login(req, ctx); });
    router.add("POST", "/api/v1/auth/refresh",
               [ctx](const http::Request& req) { return refresh(req, ctx); });
    router.add("POST", "/api/v1/auth/logout",
               [ctx](const http::Request& req) { return logout(req, ctx); });
    router.add("GET", "/api/v1/auth/me",
               [ctx](const http::Request& req) { return me(req, ctx); });
}

http::Response AuthHandler::login(const http::Request& req, AuthContext* ctx) {
    json body;
    try {
        body = json::parse(req.body);
    } catch (...) {
        return errJson(400, 400, "invalid json");
    }
    // 仅支持短信验证码登录：手机号 + 短信验证码确认身份（scene=login）
    std::string phone = body.value("phone", "");
    std::string smsCode = body.value("sms_code", "");
    if (phone.empty() || smsCode.empty())
        return errJson(400, 400, "phone and sms code required");
    UserRepo users(*ctx->conn);
    std::optional<UserRecord> u = users.findByPhone(phone);

    // 一次性引导后门：超管账号（main.cpp 启动时自动创建）在首次登录前可用 999999 直接放行。
    // 判断依据：admin 的 last_bonus_date 为空 = 从未成功登录过。首次登录后 grantLoginBonus
    // 会写入当天日期，此后 999999 永久失效，任何人都必须走真实短信验证码。
    bool adminBackdoor = false;
    if (smsCode == "999999" && u && u->global_role == "super_admin") {
        std::vector<db::Row> rows;
        std::string lastDate;
        ctx->conn->query("SELECT last_bonus_date FROM users WHERE id=" +
                         std::to_string(u->id), rows);
        if (!rows.empty() && !rows[0].values.empty())
            lastDate = rows[0].values[0];
        if (lastDate.empty()) {
            adminBackdoor = true;
            log::info("bootstrap backdoor: 超管首次登录直接放行（无需短信）account=" + u->account);
        }
    }

    // 短信验证码校验（一次性、需通过 /sms/send 获取）
    if (!adminBackdoor && !SmsService::verify(phone, "login", smsCode))
        return errJson(401, 401, "invalid sms code");

    // 无账号 -> 首次登录自动注册（随机用户名，用户后续可在设置中自行修改）
    if (!u) {
        std::string account;
        for (int i = 0; i < 5; i++) {
            account = "user_" + auth::randomToken().substr(0, 8);
            if (!users.findByAccount(account)) break;
        }
        if (account.empty())
            return errJson(500, 500, "failed to generate account");

        UserRecord nu;
        nu.account = account;
        nu.display_name = account;
        nu.phone = phone;
        nu.global_role = "normal";
        nu.affiliation = "external";
        nu.main_level = 0;
        nu.sub_rank = 0;
        nu.status = "enabled";
        int64_t id = users.create(nu);
        if (id <= 0) return errJson(500, 500, "register failed");
        u = users.findById(id);
        if (!u) return errJson(500, 500, "register failed");
        log::info("first login auto-register: " + account + " (phone=" + phone + ")");
    }

    if (u->status == "disabled") {
        return errJson(401, 401, "invalid credentials");
    }
    if (u->status == "pending") {
        return errJson(403, 403, "account pending approval, please contact your superior");
    }

    // 内部人员登录奖励：首次 1000 初始点数，之后每日 100。外部人员不发放。
    int64_t bonus = grantLoginBonus(*ctx->conn, *u);
    if (bonus > 0) {
        // 重新读取，保证返回的 points 是发放后的最新值
        auto refreshed = users.findById(u->id);
        if (refreshed) u = refreshed;
    }

    // 签发令牌
    auto now = time_util::nowSec();
    auth::JwtClaims accessClaims;
    accessClaims.uid = std::to_string(u->id);
    accessClaims.account = u->account;
    accessClaims.global_role = u->global_role;
    accessClaims.affiliation = u->affiliation;
    accessClaims.main_level = u->main_level;
    accessClaims.type = "access";
    accessClaims.iat = now;
    accessClaims.exp = now + ctx->config->jwt_access_ttl;
    std::string accessToken = ctx->jwt->sign(accessClaims);

    // refresh token：随机原文 + 存哈希
    std::string refreshRaw = auth::randomToken();
    std::string refreshHash = str::toHex(
        (const unsigned char*)refreshRaw.data(), refreshRaw.size());
    TokenRepo tokens(*ctx->conn);
    std::string refreshExp = time_util::addSecondsUtc(ctx->config->jwt_refresh_ttl);
    if (!tokens.saveRefresh(u->id, refreshHash, refreshExp)) {
        return errJson(500, 500, "db error");
    }

    json j;
    j["code"] = 0;
    j["message"] = "ok";
    json data;
    data["access_token"] = accessToken;
    data["refresh_token"] = refreshRaw;
    data["token_type"] = "Bearer";
    data["expires_in"] = ctx->config->jwt_access_ttl;
    data["user"] = userJson(*u);
    data["bonus"] = bonus;
    j["data"] = data;
    log::info("user login: " + u->account);
    return http::Response::ok(j.dump());
}

http::Response AuthHandler::refresh(const http::Request& req, AuthContext* ctx) {
    json body;
    try {
        body = json::parse(req.body);
    } catch (...) {
        return errJson(400, 400, "invalid json");
    }
    std::string refreshToken = body.value("refresh_token", "");
    if (refreshToken.empty())
        return errJson(400, 400, "refresh_token required");

    std::string hash = str::toHex(
        (const unsigned char*)refreshToken.data(), refreshToken.size());

    // 查找该 token 对应的用户（通过 token_hash 反查）
    // 简化：用 hash 前缀匹配。这里用一条查询拿到 user_id
    std::vector<db::Row> rows;
    std::string sql =
        "SELECT user_id FROM refresh_tokens WHERE token_hash='" +
        db::escape(ctx->conn->raw(), hash) + "' AND revoked=0 LIMIT 1";
    if (!ctx->conn->query(sql, rows) || rows.empty()) {
        return errJson(401, 401, "refresh token invalid");
    }
    int64_t userId = std::stoll(rows[0].values[0]);

    TokenRepo tokens(*ctx->conn);
    if (!tokens.consumeRefresh(userId, hash, time_util::nowSec())) {
        return errJson(401, 401, "refresh token invalid or expired");
    }

    UserRepo users(*ctx->conn);
    auto u = users.findById(userId);
    if (!u || u->status == "disabled")
        return errJson(401, 401, "invalid credentials");

    auto now = time_util::nowSec();
    auth::JwtClaims c;
    c.uid = std::to_string(u->id);
    c.account = u->account;
    c.global_role = u->global_role;
    c.affiliation = u->affiliation;
    c.type = "access";
    c.iat = now;
    c.exp = now + ctx->config->jwt_access_ttl;
    std::string accessToken = ctx->jwt->sign(c);

    std::string newRefresh = auth::randomToken();
    std::string newHash = str::toHex(
        (const unsigned char*)newRefresh.data(), newRefresh.size());
    tokens.saveRefresh(u->id, newHash,
                       time_util::addSecondsUtc(ctx->config->jwt_refresh_ttl));

    json j;
    j["code"] = 0;
    j["message"] = "ok";
    json data;
    data["access_token"] = accessToken;
    data["refresh_token"] = newRefresh;
    data["token_type"] = "Bearer";
    data["expires_in"] = ctx->config->jwt_access_ttl;
    j["data"] = data;
    return http::Response::ok(j.dump());
}

http::Response AuthHandler::logout(const http::Request& req, AuthContext* ctx) {
    json body;
    try {
        body = json::parse(req.body);
    } catch (...) {
        return errJson(400, 400, "invalid json");
    }
    std::string refreshToken = body.value("refresh_token", "");
    if (refreshToken.empty())
        return errJson(400, 400, "refresh_token required");
    std::string hash = str::toHex(
        (const unsigned char*)refreshToken.data(), refreshToken.size());

    TokenRepo tokens(*ctx->conn);
    std::vector<db::Row> rows;
    std::string sql = "SELECT user_id FROM refresh_tokens WHERE token_hash='" +
                      db::escape(ctx->conn->raw(), hash) + "' LIMIT 1";
    if (ctx->conn->query(sql, rows) && !rows.empty()) {
        int64_t uid = std::stoll(rows[0].values[0]);
        tokens.consumeRefresh(uid, hash, time_util::nowSec());
    }
    json j;
    j["code"] = 0;
    j["message"] = "ok";
    j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

http::Response AuthHandler::me(const http::Request& req, AuthContext* ctx) {
    auth::JwtClaims claims;
    if (!authenticateRequest(req, ctx, claims))
        return errJson(401, 401, "unauthorized");
    int64_t uid = std::stoll(claims.uid);
    UserRepo users(*ctx->conn);
    auto u = users.findById(uid);
    if (!u) return errJson(404, 404, "user not found");

    json j;
    j["code"] = 0;
    j["message"] = "ok";
    j["data"] = userJson(*u);
    return http::Response::ok(j.dump());
}

void HealthHandler::registerRoutes(http::Router& router) {
    router.add("GET", "/health",
               [](const http::Request& req) { return ping(req); });
}

http::Response HealthHandler::ping(const http::Request& req) {
    json j;
    j["status"] = "ok";
    j["code"] = 0;
    return http::Response::ok(j.dump());
}

}  // namespace evwang