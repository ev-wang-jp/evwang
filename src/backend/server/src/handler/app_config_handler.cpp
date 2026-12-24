#include "handler/app_config_handler.h"

#include <ctime>
#include <mutex>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "db/engine.h"
#include "util/guard.h"
#include "util/log.h"

using json = nlohmann::json;

namespace evwang {

namespace {

std::mutex g_configMutex;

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
    if (!eng.hasTable("app_config")) {
        std::vector<db::ColumnDef> cols;
        cols.push_back(mkcol("id", "", false, true));
        cols.push_back(mkcol("config_key", "", true, false));    // 如 sms_ak, deepseek_key
        cols.push_back(mkcol("config_value", "", true, false));  // 实际值
        cols.push_back(mkcol("description", "", true, false));  // 说明文字
        cols.push_back(mkcol("updated_at", "", true, false));
        eng.createTable("app_config", cols, {{"config_key"}});
        eng.persist("app_config");
    }
}

// 取某个 key 的值；不存在返回空串
std::string getConfig(const std::string& key) {
    auto& eng = db::Engine::instance();
    std::vector<std::vector<std::string>> rows;
    eng.query("SELECT config_value FROM app_config WHERE config_key='"
              + sqlEscape(key) + "' LIMIT 1", rows);
    if (rows.empty()) return "";
    return rows[0].empty() ? "" : rows[0][0];
}

// 写某个 key 的值（upsert）
void setConfig(const std::string& key, const std::string& value, const std::string& desc) {
    auto& eng = db::Engine::instance();
    std::vector<std::vector<std::string>> rows;
    eng.query("SELECT id FROM app_config WHERE config_key='"
              + sqlEscape(key) + "' LIMIT 1", rows);
    std::string ts = nowStr();
    if (rows.empty()) {
        eng.exec("INSERT INTO app_config(config_key,config_value,description,updated_at) VALUES('"
                 + sqlEscape(key) + "','" + sqlEscape(value) + "','"
                 + sqlEscape(desc) + "','" + ts + "')");
    } else {
        eng.exec("UPDATE app_config SET config_value='" + sqlEscape(value)
                 + "',description='" + sqlEscape(desc)
                 + "',updated_at='" + ts + "' WHERE config_key='"
                 + sqlEscape(key) + "'");
    }
    eng.persist("app_config");
}

}  // namespace

http::Response AppConfigHandler::list(const http::Request& req, Guard* g) {
    Actor a;
    if (!g->resolve(req, a)) return guardErr(401, 401, "未登录");
    if (!g->requireLevel(a, 4)) return guardErr(403, 403, "需要 4 级及以上管理员权限");

    std::lock_guard<std::mutex> lk(g_configMutex);
    ensureSchema();

    auto& eng = db::Engine::instance();
    std::vector<std::vector<std::string>> rows;
    eng.query("SELECT config_key,config_value,description FROM app_config ORDER BY config_key", rows);

    json arr = json::array();
    for (const auto& r : rows) {
        json item;
        item["key"] = r.size() > 0 ? r[0] : "";
        item["value"] = r.size() > 1 ? r[1] : "";
        item["description"] = r.size() > 2 ? r[2] : "";
        arr.push_back(item);
    }
    return okJson({{"items", arr}});
}

http::Response AppConfigHandler::update(const http::Request& req, Guard* g) {
    Actor a;
    if (!g->resolve(req, a)) return guardErr(401, 401, "未登录");
    if (!g->requireLevel(a, 4)) return guardErr(403, 403, "需要 4 级及以上管理员权限");

    json body;
    try {
        body = json::parse(req.body.empty() ? "{}" : req.body);
    } catch (...) {
        return errJson(400, 400, "invalid json body");
    }

    if (!body.contains("key") || !body["key"].is_string())
        return errJson(400, 400, "missing 'key'");

    std::string key = body["key"];
    std::string value = body.value("value", "");
    std::string desc = body.value("description", "");

    // 允许的 key 白名单（防止乱写）
    static const std::vector<std::string> allowed = {
        "sms_access_key_id",
        "sms_access_key_secret",
        "sms_sign_name",
        "sms_endpoint",
        "sms_template_register",
        "sms_template_change_password",
        "sms_template_login",
        "email_host",
        "email_port",
        "email_username",
        "email_password",
        "email_from",
        "deepseek_api_key",
        "deepseek_base_url",
        "openai_api_key",
        "openai_base_url",
        "doubao_api_key",
    };
    bool ok = false;
    for (const auto& k : allowed) {
        if (k == key) { ok = true; break; }
    }
    if (!ok) return errJson(400, 400, "unknown config key: " + key);

    std::lock_guard<std::mutex> lk(g_configMutex);
    ensureSchema();
    setConfig(key, value, desc);

    log::info("app_config updated: " + key + " by uid=" + std::to_string(a.uid));
    return okJson({{"key", key}, {"updated", true}});
}

void AppConfigHandler::registerRoutes(http::Router& router, Guard* guard) {
    router.add("GET", "/api/v1/admin/config",
               [guard](const http::Request& req) { return AppConfigHandler::list(req, guard); });
    router.add("PUT", "/api/v1/admin/config",
               [guard](const http::Request& req) { return AppConfigHandler::update(req, guard); });
    // 内部接口：llm_server / lead_server 等子服务启动时拉 Key（无需鉴权，仅内网）
    router.add("GET", "/api/v1/internal/config",
               [](const http::Request& req) { return AppConfigHandler::internalGet(req); });
}

http::Response AppConfigHandler::internalGet(const http::Request& req) {
    // 内部接口：子服务拉 Key（无需鉴权，仅内网 127.0.0.1 可访问）
    // 生产环境通过 nginx 限制仅内网调用

    std::string key = req.queryValue("key");
    if (key.empty()) {
        // 没传 key 就返回全部（只返回 value，不返回 description）
        std::lock_guard<std::mutex> lk(g_configMutex);
        ensureSchema();
        auto& eng = db::Engine::instance();
        std::vector<std::vector<std::string>> rows;
        eng.query("SELECT config_key,config_value FROM app_config", rows);
        json j = json::object();
        for (const auto& r : rows) {
            if (r.size() >= 2) j[r[0]] = r[1];
        }
        return okJson(j);
    }

    std::lock_guard<std::mutex> lk(g_configMutex);
    ensureSchema();
    std::string val = getConfig(key);
    return okJson({{"key", key}, {"value", val}});
}

}  // namespace evwang