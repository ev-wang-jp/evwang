#include "handler/contact_handler.h"

#include <nlohmann/json.hpp>

#include "db/db_util.h"
#include "util/string.h"

using json = nlohmann::json;

namespace evwang {

namespace {
std::string cidPath(const std::string& pathOnly, const std::string& pre) {
    size_t pos = pathOnly.find(pre);
    if (pos != 0) return "";
    std::string rest = pathOnly.substr(pre.size());
    auto slash = rest.find('/');
    return rest.substr(0, slash);
}
}  // namespace

void ContactHandler::registerRoutes(http::Router& router, Guard* guard) {
    // 公开主页「联系我们」表单提交：无需登录
    router.add("POST", "/api/v1/contact",
               [guard](const http::Request& r) { return submit(r, guard); });
    // 消息管理（内部）：带 / 前缀动态分派
    router.add("GET", "/api/v1/messages",
               [guard](const http::Request& r) { return list(r, guard); });
    router.add("GET", "/api/v1/messages/",
               [guard](const http::Request& r) {
                   if (r.pathOnly.find("/unread-count") != std::string::npos)
                       return unreadCount(r, guard);
                   return detail(r, guard);
               });
    router.add("PUT", "/api/v1/messages/",
               [guard](const http::Request& r) { return markRead(r, guard); });
    router.add("DELETE", "/api/v1/messages/",
               [guard](const http::Request& r) { return del(r, guard); });
}

http::Response ContactHandler::submit(const http::Request& req, Guard* g) {
    json body;
    try { body = json::parse(req.body); }
    catch (...) { return guardErr(400, 400, "invalid json"); }
    std::string name = str::trim(body.value("name", ""));
    std::string contact = str::trim(body.value("contact", ""));
    std::string subject = str::trim(body.value("subject", ""));
    std::string content = str::trim(body.value("content", ""));
    if (name.empty() || contact.empty() || content.empty())
        return guardErr(400, 400, "name, contact and content are required");

    std::string sql =
        "INSERT INTO contact_messages (name, contact, subject, content, status) "
        "VALUES ('" + db::escape(g->conn()->raw(), name) + "','" +
        db::escape(g->conn()->raw(), contact) + "','" +
        db::escape(g->conn()->raw(), subject) + "','" +
        db::escape(g->conn()->raw(), content) + "','new')";
    if (g->conn()->exec(sql) < 0) return guardErr(500, 500, "db error");

    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

http::Response ContactHandler::list(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->internalOnly(actor)) return guardErr(403, 403, "internal only");

    std::string status = req.queryValue("status");
    std::string sql =
        "SELECT id,name,contact,subject,content,status,created_at "
        "FROM contact_messages ";
    if (status == "new" || status == "read")
        sql += "WHERE status='" + status + "' ";
    sql += "ORDER BY id DESC LIMIT 500";

    std::vector<db::Row> rows;
    if (!g->conn()->query(sql, rows)) return guardErr(500, 500, "db error");
    json arr = json::array();
    for (auto& r : rows) {
        if (r.values.size() < 7) continue;
        arr.push_back(json{{"id", std::stoll(r.values[0])}, {"name", r.values[1]},
                           {"contact", r.values[2]}, {"subject", r.values[3]},
                           {"content", r.values[4]}, {"status", r.values[5]},
                           {"created_at", r.values[6]}});
    }
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = arr;
    return http::Response::ok(j.dump());
}

http::Response ContactHandler::detail(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->internalOnly(actor)) return guardErr(403, 403, "internal only");
    std::string id = cidPath(req.pathOnly, "/api/v1/messages/");
    if (id.empty()) return guardErr(400, 400, "bad id");
    std::vector<db::Row> rows;
    std::string sql =
        "SELECT id,name,contact,subject,content,status,created_at FROM contact_messages WHERE id=" + id;
    if (!g->conn()->query(sql, rows) || rows.empty())
        return guardErr(404, 404, "message not found");
    auto& r = rows[0];
    json o;
    o["id"] = std::stoll(r.values[0]); o["name"] = r.values[1];
    o["contact"] = r.values[2]; o["subject"] = r.values[3];
    o["content"] = r.values[4]; o["status"] = r.values[5]; o["created_at"] = r.values[6];
    // 查看即标记已读
    g->conn()->exec("UPDATE contact_messages SET status='read' WHERE id=" + id);
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = o;
    return http::Response::ok(j.dump());
}

http::Response ContactHandler::markRead(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->internalOnly(actor)) return guardErr(403, 403, "internal only");
    std::string id = cidPath(req.pathOnly, "/api/v1/messages/");
    if (id.empty()) return guardErr(400, 400, "bad id");
    if (g->conn()->exec("UPDATE contact_messages SET status='read' WHERE id=" + id) < 0)
        return guardErr(500, 500, "db error");
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

http::Response ContactHandler::del(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->internalOnly(actor)) return guardErr(403, 403, "internal only");
    std::string id = cidPath(req.pathOnly, "/api/v1/messages/");
    if (id.empty()) return guardErr(400, 400, "bad id");
    if (g->conn()->exec("DELETE FROM contact_messages WHERE id=" + id) < 0)
        return guardErr(500, 500, "db error");
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

http::Response ContactHandler::unreadCount(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->internalOnly(actor)) return guardErr(403, 403, "internal only");
    std::vector<db::Row> rows;
    std::string sql = "SELECT COUNT(*) AS c FROM contact_messages WHERE status='new'";
    int n = 0;
    if (g->conn()->query(sql, rows) && !rows.empty() && !rows[0].values.empty())
        n = std::atoi(rows[0].values[0].c_str());
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = json{{"unread", n}};
    return http::Response::ok(j.dump());
}

}  // namespace evwang