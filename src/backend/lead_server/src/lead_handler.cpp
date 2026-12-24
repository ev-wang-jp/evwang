#include "lead_handler.h"

#include <ctime>
#include <mutex>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "auth/jwt.h"
#include "db/engine.h"
#include "http/router.h"
#include "util/log.h"

using json = nlohmann::json;

namespace evwang {

namespace {

std::mutex g_dbMutex;
auth::Jwt* g_jwt = nullptr;

// 每个账号默认额度：首次免费 1 次，之后每次扣 1 点，共 10 次上限
constexpr int64_t kDefaultQuota = 10;

http::Response errJson(int status, int code, const std::string& msg) {
    json j;
    j["code"] = code;
    j["message"] = msg;
    j["data"] = nullptr;
    return http::Response::json(status, j.dump());
}

http::Response okJson(const json& data) {
    json j;
    j["code"] = 0;
    j["message"] = "ok";
    j["data"] = data;
    return http::Response::ok(j.dump());
}

std::string sqlEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 4);
    for (char c : s) {
        if (c == '\'') out += "''";
        else out += c;
    }
    return out;
}

std::string nowStr() {
    return std::to_string((long long)std::time(nullptr));
}

// 解析 Bearer JWT；无 token / 验签失败时回退为 guest
bool resolveActor(const http::Request& req, auth::JwtClaims& out) {
    out.uid = "0";
    out.account = "guest";
    if (!g_jwt) return true;
    std::string auth;
    if (!req.header("authorization", auth)) return true;
    const std::string prefix = "Bearer ";
    if (auth.size() <= prefix.size() || auth.compare(0, prefix.size(), prefix) != 0)
        return true;
    auth::JwtClaims claims;
    if (!g_jwt->verify(auth.substr(prefix.size()), claims)) return true;
    out = claims;
    return true;
}

db::ColumnDef mkcol(const std::string& n, const std::string& d, bool hd, bool ai) {
    db::ColumnDef c;
    c.name = n;
    c.default_ = d;
    c.has_default = hd;
    c.auto_incr = ai;
    c.not_null = true;
    return c;
}

void ensureSchema() {
    auto& eng = db::Engine::instance();
    if (!eng.hasTable("lead_quota")) {
        std::vector<db::ColumnDef> cols;
        cols.push_back(mkcol("id", "", false, true));
        cols.push_back(mkcol("user_id", "0", true, false));
        cols.push_back(mkcol("account", "guest", true, false));
        cols.push_back(mkcol("used_count", "0", true, false));
        cols.push_back(mkcol("quota_limit", std::to_string(kDefaultQuota), true, false));
        cols.push_back(mkcol("last_at", "", true, false));
        eng.createTable("lead_quota", cols, {});
        eng.persist("lead_quota");
    }
}

// 取某账号的用量行；不存在则创建一行（默认额度）。返回 used_count / quota_limit
bool loadQuotaRow(const std::string& account, int64_t& userId,
                  int64_t& used, int64_t& limit) {
    auto& eng = db::Engine::instance();
    std::vector<std::vector<std::string>> rows;
    eng.query("SELECT id,user_id,used_count,quota_limit FROM lead_quota WHERE account='"
              + sqlEscape(account) + "' LIMIT 1", rows);
    if (rows.empty()) {
        eng.exec("INSERT INTO lead_quota(user_id,account,used_count,quota_limit,last_at) VALUES("
                 + std::to_string(userId) + ",'" + sqlEscape(account) + "',0,"
                 + std::to_string(kDefaultQuota) + ",'" + nowStr() + "')");
        eng.persist("lead_quota");
        used = 0;
        limit = kDefaultQuota;
        return true;
    }
    // rows[0]: id, user_id, used_count, quota_limit
    try {
        userId = rows[0].size() > 1 ? std::stoll(rows[0][1]) : 0;
        used = rows[0].size() > 2 ? std::stoll(rows[0][2]) : 0;
        limit = rows[0].size() > 3 ? std::stoll(rows[0][3]) : kDefaultQuota;
    } catch (...) {
        used = 0;
        limit = kDefaultQuota;
    }
    return true;
}

}  // namespace

void LeadHandler::init(auth::Jwt* jwt) {
    g_jwt = jwt;
    ensureSchema();
}

http::Response LeadHandler::ping(const http::Request&) {
    return okJson({{"service", "lead_server"}, {"status", "up"}});
}

http::Response LeadHandler::quotaInfo(const http::Request& req) {
    auth::JwtClaims claims;
    resolveActor(req, claims);

    int64_t uid = 0;
    try { uid = std::stoll(claims.uid); } catch (...) { uid = 0; }
    const std::string account = claims.account.empty() ? "guest" : claims.account;

    std::lock_guard<std::mutex> lk(g_dbMutex);
    int64_t used = 0, limit = kDefaultQuota;
    loadQuotaRow(account, uid, used, limit);

    return okJson({
        {"account", account},
        {"used_count", used},
        {"quota_limit", limit},
        {"remaining", limit > used ? limit - used : (int64_t)0},
        {"first_free_remaining", used == 0 ? 1 : 0}
    });
}

http::Response LeadHandler::consumeQuota(const http::Request& req) {
    auth::JwtClaims claims;
    resolveActor(req, claims);
    // 匿名 guest 不允许扣减（必须登录才能使用获客抓取额度）
    if (claims.uid.empty() || claims.uid == "0")
        return errJson(401, 401, "unauthorized: 请先登录");

    int64_t uid = 0;
    try { uid = std::stoll(claims.uid); } catch (...) { uid = 0; }
    const std::string account = claims.account.empty() ? "user" : claims.account;

    std::lock_guard<std::mutex> lk(g_dbMutex);
    int64_t used = 0, limit = kDefaultQuota;
    loadQuotaRow(account, uid, used, limit);

    // 每个账号首次免费（used==0 时不扣点，只计数）；之后每次扣 1
    bool free = (used == 0);
    if (!free && used >= limit)
        return errJson(402, 402, "额度已用尽，请联系管理员充值");

    int64_t nextUsed = used + 1;
    {
        auto& eng = db::Engine::instance();
        eng.exec("UPDATE lead_quota SET used_count=" + std::to_string(nextUsed)
                 + ",user_id=" + std::to_string(uid)
                 + ",last_at='" + nowStr() + "' WHERE account='" + sqlEscape(account) + "'");
        eng.persist("lead_quota");
    }

    log::info("lead consume: " + account + " used=" + std::to_string(nextUsed)
              + (free ? " (free)" : " (charged)"));

    return okJson({
        {"account", account},
        {"used_count", nextUsed},
        {"quota_limit", limit},
        {"remaining", limit > nextUsed ? limit - nextUsed : (int64_t)0},
        {"free", free},
        {"message", free ? "本次免费（首次使用）" : "已扣减 1 次额度"}
    });
}

void LeadHandler::registerRoutes(http::Router& router) {
    router.add("GET", "/api/v1/leadgen/ping",
               [](const http::Request& req) { return LeadHandler::ping(req); });
    router.add("GET", "/api/v1/leadgen/quota",
               [](const http::Request& req) { return LeadHandler::quotaInfo(req); });
    router.add("POST", "/api/v1/leadgen/quota/consume",
               [](const http::Request& req) { return LeadHandler::consumeQuota(req); });
}

}  // namespace evwang