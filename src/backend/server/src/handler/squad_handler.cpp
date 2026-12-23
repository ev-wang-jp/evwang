#include "handler/squad_handler.h"

#include <cstdlib>
#include <string>

#include <nlohmann/json.hpp>

#include "db/db_util.h"
#include "util/log.h"
#include "util/string.h"

using json = nlohmann::json;

namespace evwang {

namespace {

// 客户端后端接口沿用扁平 JSON 约定（直接读顶层字段）
http::Response okReply(const json& data) {
    return http::Response::ok(data.dump());
}

// 简单的单引号转义，避免标题/描述注入
std::string esc(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '\'') out += "''";
        else out += c;
    }
    return out;
}

bool codeExists(db::Conn* conn, const std::string& no) {
    std::vector<db::Row> r;
    std::string sql = "SELECT id FROM squads WHERE code='" + no +
                      "' AND status IN('open','full')";
    return conn->query(sql, r) && !r.empty();
}

// 6 位数字房间邀请码（不重复）
std::string genCode(db::Conn* conn) {
    for (int i = 0; i < 64; i++) {
        std::string no;
        for (int k = 0; k < 6; k++) no.push_back('0' + std::rand() % 10);
        if (!codeExists(conn, no)) return no;
    }
    return "000000";
}

}  // namespace

void SquadHandler::registerRoutes(http::Router& router, Guard* guard) {
    router.add("POST", "/api/v1/squad/create",
               [guard](const http::Request& req) { return createSquad(req, guard); });
    router.add("GET", "/api/v1/squad/list",
               [guard](const http::Request& req) { return listSquads(req, guard); });
    router.add("POST", "/api/v1/squad/join",
               [guard](const http::Request& req) { return joinSquad(req, guard); });
    router.add("POST", "/api/v1/squad/leave",
               [guard](const http::Request& req) { return leaveSquad(req, guard); });
    router.add("GET", "/api/v1/squad/members",
               [guard](const http::Request& req) { return members(req, guard); });
    router.add("POST", "/api/v1/squad/close",
               [guard](const http::Request& req) { return closeSquad(req, guard); });
}

http::Response SquadHandler::createSquad(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    json body;
    try { body = json::parse(req.body); } catch (...) { return guardErr(400, 400, "invalid json"); }
    std::string title = body.value("title", "");
    std::string desc = body.value("desc", "");
    if (title.empty()) return guardErr(400, 400, "title required");

    db::Conn* conn = g->conn();
    std::string code = genCode(conn);
    std::string sql = "INSERT INTO squads(code,title,description,host_id) VALUES('" + code +
                      "','" + esc(title) + "','" + esc(desc) + "'," +
                      std::to_string(actor.uid) + ")";
    if (conn->exec(sql) < 0) return guardErr(500, 500, "db insert failed");
    std::vector<db::Row> r;
    conn->query("SELECT LAST_INSERT_ID()", r);
    std::string id = (r.empty() || r[0].values[0].empty()) ? "0" : r[0].values[0];

    // 房主自动入房
    conn->exec("INSERT IGNORE INTO squad_members(squad_id,user_id) VALUES(" + id + "," +
               std::to_string(actor.uid) + ")");

    json data;
    data["id"] = id;
    data["code"] = code;
    data["title"] = title;
    return okReply(data);
}

http::Response SquadHandler::listSquads(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    db::Conn* conn = g->conn();

    std::string typeReq = req.queryValue("type");  // my=只看我加入的
    std::string where = "'open' OR s.status='full'";
    std::string having = "";
    if (typeReq == "my") {
        where = "'open' OR s.status='full'";
        having = "HAVING GROUP_CONCAT(DISTINCT m.user_id) LIKE '%" +
                 std::to_string(actor.uid) + "%'";
    }

    std::string sql =
        "SELECT s.id,s.code,s.title,s.description,s.host_id,u.display_name AS host_name,"
        "s.status,s.created_at,COUNT(DISTINCT m.user_id) AS cnt "
        "FROM squads s LEFT JOIN squad_members m ON m.squad_id=s.id "
        "LEFT JOIN users u ON u.id=s.host_id "
        "WHERE s.status=" + where + " "
        "GROUP BY s.id " + having + " ORDER BY s.created_at DESC";
    std::vector<db::Row> rows;
    conn->query(sql, rows);

    json arr = json::array();
    for (auto& r : rows) {
        json it;
        it["id"] = r.values[0];
        it["code"] = r.values[1];
        it["title"] = r.values[2];
        it["desc"] = r.values[3];
        it["hostId"] = r.values[4];
        it["hostName"] = r.values[5].empty() ? r.values[4] : r.values[5];
        it["status"] = r.values[6];
        it["createdAt"] = r.values[7];
        it["memberCount"] = r.values.size() > 8 ? r.values[8] : "0";
        arr.push_back(it);
    }
    json data;
    data["squads"] = arr;
    return okReply(data);
}

http::Response SquadHandler::joinSquad(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    json body;
    try { body = json::parse(req.body); } catch (...) { return guardErr(400, 400, "invalid json"); }
    std::string code = body.value("code", "");
    std::string id = body.value("squadId", "");
    if (code.empty() && id.empty()) return guardErr(400, 400, "code/squadId required");

    db::Conn* conn = g->conn();
    std::string where = code.empty() ? ("s.id=" + id) : ("s.code='" + code + "'");
    std::string sql = "SELECT s.id,s.status FROM squads s WHERE " + where +
                      " AND s.status IN('open','full') LIMIT 1";
    std::vector<db::Row> rows;
    if (!conn->query(sql, rows) || rows.empty())
        return guardErr(404, 404, "squad not found");

    std::string sid = rows[0].values[0];
    if (conn->exec("INSERT IGNORE INTO squad_members(squad_id,user_id) VALUES(" + sid + "," +
                   std::to_string(actor.uid) + ")") < 0)
        return guardErr(500, 500, "db insert failed");

    json data;
    data["ok"] = true;
    data["squadId"] = sid;
    return okReply(data);
}

http::Response SquadHandler::leaveSquad(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    json body;
    try { body = json::parse(req.body); } catch (...) { return guardErr(400, 400, "invalid json"); }
    std::string sid = body.value("squadId", "");
    if (sid.empty()) return guardErr(400, 400, "squadId required");

    db::Conn* conn = g->conn();
    conn->exec("DELETE FROM squad_members WHERE squad_id=" + sid +
               " AND user_id=" + std::to_string(actor.uid));

    json data;
    data["ok"] = true;
    return okReply(data);
}

http::Response SquadHandler::members(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    const std::string sid = req.queryValue("squadId");
    if (sid.empty()) return guardErr(400, 400, "squadId required");

    db::Conn* conn = g->conn();
    std::vector<db::Row> rows;
    std::string sql =
        "SELECT u.id,u.display_name,u.account "
        "FROM squad_members m JOIN users u ON u.id=m.user_id "
        "WHERE m.squad_id='" + sid + "' ORDER BY m.created_at ASC";
    conn->query(sql, rows);

    json arr = json::array();
    for (auto& r : rows) {
        json it;
        it["userId"] = r.values[0];
        it["displayName"] = r.values[1].empty() ? r.values[2] : r.values[1];
        arr.push_back(it);
    }
    json data;
    data["squadId"] = sid;
    data["members"] = arr;
    return okReply(data);
}

http::Response SquadHandler::closeSquad(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    json body;
    try { body = json::parse(req.body); } catch (...) { return guardErr(400, 400, "invalid json"); }
    std::string sid = body.value("squadId", "");
    if (sid.empty()) return guardErr(400, 400, "squadId required");

    db::Conn* conn = g->conn();
    // 仅房主可解散
    std::vector<db::Row> r;
    std::string chk = "SELECT id FROM squads WHERE id=" + sid +
                      " AND host_id=" + std::to_string(actor.uid) +
                      " AND status IN('open','full')";
    if (!conn->query(chk, r) || r.empty())
        return guardErr(403, 403, "only host can close");

    conn->exec("UPDATE squads SET status='closed' WHERE id=" + sid);
    conn->exec("DELETE FROM squad_members WHERE squad_id=" + sid);

    json data;
    data["ok"] = true;
    return okReply(data);
}

}  // namespace evwang