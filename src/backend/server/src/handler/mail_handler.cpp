#include "handler/mail_handler.h"

#include <nlohmann/json.hpp>

#include "db/db_util.h"
#include "service/mail_service.h"
#include "util/string.h"

using json = nlohmann::json;

namespace evwang {

namespace {
std::string pathId(const std::string& pathOnly, const std::string& pre) {
    size_t pos = pathOnly.find(pre);
    if (pos != 0) return "";
    std::string rest = pathOnly.substr(pre.size());
    auto slash = rest.find('/');
    return rest.substr(0, slash);
}
}  // namespace

void MailHandler::registerRoutes(http::Router& router, Guard* guard) {
    router.add("POST", "/api/v1/mails/send",
               [guard](const http::Request& r) { return send(r, guard); });
    router.add("POST", "/api/v1/mails/draft",
               [guard](const http::Request& r) { return saveDraft(r, guard); });
    router.add("GET", "/api/v1/mails",
               [guard](const http::Request& r) {
                   if (r.pathOnly.find("/unread-count") != std::string::npos)
                       return unreadCount(r, guard);
                   return list(r, guard);
               });
    router.add("GET", "/api/v1/mails/",
               [guard](const http::Request& r) { return detail(r, guard); });
    router.add("PUT", "/api/v1/mails/",
               [guard](const http::Request& r) {
                   std::string p = r.pathOnly;
                   if (p.find("/read") != std::string::npos) return markRead(r, guard);
                   return guardErr(404, 404, "unknown");
               });
    router.add("DELETE", "/api/v1/mails/",
               [guard](const http::Request& r) { return del(r, guard); });
}

http::Response MailHandler::send(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    json body;
    try { body = json::parse(req.body); }
    catch (...) { return guardErr(400, 400, "invalid json"); }
    std::string to = body.value("to", "");
    std::string subj = body.value("subject", "");
    std::string text = body.value("body", "");
    if (to.empty() || subj.empty()) return guardErr(400, 400, "to/subject required");
    MailService mail(*g->cfg(), *g->conn());
    std::string err;
    int64_t id = mail.sendInternal(actor.uid, to, subj, text, err);
    if (id < 0) return guardErr(400, 400, err.empty() ? "send failed" : err);
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = json{{"id", id}};
    return http::Response::ok(j.dump());
}

http::Response MailHandler::saveDraft(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    json body;
    try { body = json::parse(req.body); }
    catch (...) { return guardErr(400, 400, "invalid json"); }
    std::string to = body.value("to", "");
    std::string subj = body.value("subject", "");
    std::string text = body.value("body", "");
    if (subj.empty() && text.empty()) return guardErr(400, 400, "subject/body required");
    MailService mail(*g->cfg(), *g->conn());
    std::string err;
    int64_t id = mail.saveDraft(actor.uid, to, subj, text, err);
    if (id < 0) return guardErr(400, 400, err.empty() ? "save failed" : err);
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = json{{"id", id}};
    return http::Response::ok(j.dump());
}

http::Response MailHandler::list(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    std::string folder = req.queryValue("folder");
    if (folder.empty()) folder = "inbox";
    MailService mail(*g->cfg(), *g->conn());
    auto ms = mail.list(actor.uid, folder);
    json arr = json::array();
    for (auto& m : ms)
        arr.push_back(json{{"id", m.id}, {"from", m.from_user}, {"to", m.to_user},
                           {"subject", m.subject}, {"is_read", m.is_read},
                           {"created_at", m.created_at}});
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = arr;
    return http::Response::ok(j.dump());
}

http::Response MailHandler::detail(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    std::string id = pathId(req.pathOnly, "/api/v1/mails/");
    if (id.empty()) return guardErr(400, 400, "bad id");
    MailService mail(*g->cfg(), *g->conn());
    auto m = mail.findById(std::stoll(id));
    if (!m) return guardErr(404, 404, "mail not found");
    json o;
    o["id"] = m->id; o["from"] = m->from_user; o["to"] = m->to_user;
    o["subject"] = m->subject; o["body"] = m->body; o["is_read"] = m->is_read;
    o["created_at"] = m->created_at;
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = o;
    return http::Response::ok(j.dump());
}

http::Response MailHandler::markRead(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    std::string id = pathId(req.pathOnly, "/api/v1/mails/");
    if (id.empty()) return guardErr(400, 400, "bad id");
    MailService mail(*g->cfg(), *g->conn());
    mail.markRead(std::stoll(id));
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

http::Response MailHandler::del(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    std::string id = pathId(req.pathOnly, "/api/v1/mails/");
    if (id.empty()) return guardErr(400, 400, "bad id");
    MailService mail(*g->cfg(), *g->conn());
    mail.softDelete(std::stoll(id));
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

http::Response MailHandler::unreadCount(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    // 账号已在 resolve() 中从 users 表查出并写入 actor.account，无需再查一次
    std::string acc = actor.account;
    int n = 0;
    std::vector<db::Row> rows;
    std::string sql = "SELECT COUNT(*) AS c FROM mails WHERE to_user='" +
                      db::escape(g->conn()->raw(), acc) +
                      "' AND folder=0 AND is_read=0";
    if (g->conn()->query(sql, rows) && !rows.empty() && !rows[0].values.empty())
        n = std::atoi(rows[0].values[0].c_str());
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = json{{"unread", n}};
    return http::Response::ok(j.dump());
}

}  // namespace evwang