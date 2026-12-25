#include "handler/live_handler.h"

#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <string>

#include <nlohmann/json.hpp>

#include "db/db_util.h"
#include "util/log.h"
#include "util/string.h"

using json = nlohmann::json;

namespace evwang {

namespace {

// 客户端（LiveService）直接读顶层字段，故返回扁平 JSON 而非 {code,message,data}
http::Response okReply(const json& data) {
    return http::Response::ok(data.dump());
}

// 生成 6~8 位不重复的数字房号
bool roomNoExists(db::Conn* conn, const std::string& no) {
    std::vector<db::Row> r;
    std::string sql = "SELECT id FROM meetings WHERE room_no='" + no + "'";
    return conn->query(sql, r) && !r.empty();
}

std::string genRoomNo(db::Conn* conn) {
    for (int i = 0; i < 32; i++) {
        int len = 6 + (std::rand() % 3);  // 6~8 位
        std::string no;
        for (int k = 0; k < len; k++) no.push_back('0' + std::rand() % 10);
        if (!roomNoExists(conn, no)) return no;
    }
    return "100000";
}

// 惰性创建公共频道（首个 /channels 请求时初始化），返回其 id
long long ensurePublicChannel(db::Conn* conn) {
    std::vector<db::Row> r;
    if (conn->query("SELECT id FROM chat_channels WHERE name='public' LIMIT 1", r) &&
        !r.empty())
        return std::stoll(r[0].values[0]);
    if (conn->exec("INSERT INTO chat_channels(name,kind,owner_id) VALUES('public','group',1)") >= 0) {
        if (conn->query("SELECT LAST_INSERT_ID()", r) && !r.empty() && !r[0].values[0].empty() &&
            r[0].values[0] != "0")
            return std::stoll(r[0].values[0]);
    }
    return 1;
}

}  // namespace

void LiveHandler::registerRoutes(http::Router& router, Guard* guard) {
    router.add("GET", "/api/v1/chat/channels",
               [guard](const http::Request& req) { return channels(req, guard); });
    router.add("POST", "/api/v1/chat/groups",
               [guard](const http::Request& req) { return createGroup(req, guard); });
    router.add("GET", "/api/v1/chat/friends",
               [guard](const http::Request& req) { return friends(req, guard); });
    router.add("POST", "/api/v1/chat/direct",
               [guard](const http::Request& req) { return openDirect(req, guard); });
    router.add("GET", "/api/v1/chat/history",
               [guard](const http::Request& req) { return history(req, guard); });
    router.add("POST", "/api/v1/chat/messages",
               [guard](const http::Request& req) { return sendMessage(req, guard); });

    router.add("GET", "/api/v1/meeting/rooms",
               [guard](const http::Request& req) { return rooms(req, guard); });
    router.add("POST", "/api/v1/meeting/rooms",
               [guard](const http::Request& req) { return createRoom(req, guard); });
    router.add("GET", "/api/v1/meeting/room",
               [guard](const http::Request& req) { return enterRoom(req, guard); });
    router.add("POST", "/api/v1/meeting/leave",
               [guard](const http::Request& req) { return leaveRoom(req, guard); });
    router.add("POST", "/api/v1/meeting/close",
               [guard](const http::Request& req) { return closeRoom(req, guard); });
    router.add("POST", "/api/v1/meeting/rename",
               [guard](const http::Request& req) { return renameRoom(req, guard); });
}

// ---- 聊天 ----
http::Response LiveHandler::channels(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    db::Conn* conn = g->conn();
    long long pub = ensurePublicChannel(conn);

    // 公共频道 + 本人创建/加入的群与单聊
    std::vector<db::Row> rows;
    std::string sql =
        "SELECT DISTINCT c.id,c.name,c.kind FROM chat_channels c "
        "LEFT JOIN chat_members m ON m.channel_id=c.id "
        "WHERE c.id=" + std::to_string(pub) +
        " OR c.owner_id=" + std::to_string(actor.uid) +
        " OR m.user_id=" + std::to_string(actor.uid) +
        " ORDER BY c.id ASC";
    conn->query(sql, rows);

    json arr = json::array();
    for (auto& r : rows) {
        const std::string cid = r.values[0];
        const std::string kind = r.values[2];
        json it;
        it["id"] = cid;
        it["kind"] = kind;
        if (std::to_string(pub) == cid) {
            it["type"] = "all";
            it["name"] = r.values[1].empty() ? "公共" : r.values[1];
        } else if (kind == "direct") {
            // 单聊：名称显示“对方”，type 固定为 direct
            it["type"] = "direct";
            std::vector<db::Row> peer;
            conn->query("SELECT u.id,IFNULL(u.display_name,u.account) FROM chat_members cm "
                        "JOIN users u ON u.id=cm.user_id "
                        "WHERE cm.channel_id=" + cid + " AND cm.user_id<>" +
                        std::to_string(actor.uid) + " LIMIT 1", peer);
            it["name"] = (!peer.empty()) ? peer[0].values[1] : r.values[1];
        } else {
            it["type"] = "group";
            it["name"] = r.values[1];
        }
        arr.push_back(it);
    }

    // 合并项目群：每个当前用户是成员的项目 = 一个 project 类型会话
    if (const Config* cfg = g->cfg()) {
        try {
            std::ifstream in(cfg->data_root + "/res/projects.json");
            if (in) {
                json pj; in >> pj;
                if (pj.contains("projects") && pj["projects"].is_array()) {
                    for (auto& p : pj["projects"]) {
                        bool isMember = false;
                        if (p.contains("members") && p["members"].is_array()) {
                            for (auto& m : p["members"]) {
                                if (m.is_string() && m.get<std::string>() == actor.account) {
                                    isMember = true; break;
                                }
                            }
                        }
                        if (!isMember) continue;
                        json it;
                        it["id"] = "project_" + std::to_string(p.value("id", (int64_t)0));
                        it["kind"] = "project";
                        it["type"] = "project";
                        it["name"] = p.value("name", "");
                        arr.push_back(it);
                    }
                }
            }
        } catch (...) {}
    }

    json data;
    data["channels"] = arr;
    data["defaultChannelId"] = std::to_string(pub);
    return okReply(data);
}

http::Response LiveHandler::friends(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    db::Conn* conn = g->conn();
    // 联系人：剔除自己后的全部注册用户（QQ 的单聊入口）
    std::vector<db::Row> rows;
    conn->query("SELECT id,IFNULL(display_name,account) FROM users "
                "WHERE id<>" + std::to_string(actor.uid) +
                " AND status='enabled' ORDER BY id ASC", rows);
    json arr = json::array();
    for (auto& r : rows) {
        json it;
        it["id"] = r.values[0];
        it["name"] = r.values[1];
        arr.push_back(it);
    }
    json data;
    data["friends"] = arr;
    return okReply(data);
}

http::Response LiveHandler::openDirect(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    json body;
    try { body = json::parse(req.body); } catch (...) { return guardErr(400, 400, "invalid json"); }
    const std::string peerId = body.value("peerId", "");
    if (peerId.empty() || peerId == std::to_string(actor.uid))
        return guardErr(400, 400, "peerId required");

    db::Conn* conn = g->conn();
    // 查找两人已存在的单聊频道
    std::vector<db::Row> r;
    conn->query("SELECT c.id FROM chat_channels c "
                "JOIN chat_members m1 ON m1.channel_id=c.id AND m1.user_id=" +
                std::to_string(actor.uid) +
                " JOIN chat_members m2 ON m2.channel_id=c.id AND m2.user_id=" + peerId +
                " WHERE c.kind='direct' LIMIT 1", r);
    std::string id;
    if (!r.empty() && !r[0].values[0].empty()) {
        id = r[0].values[0];
    } else {
        conn->exec("INSERT INTO chat_channels(name,kind,owner_id) VALUES('dm_" +
                   std::to_string(actor.uid) + "_" + peerId + "','direct'," +
                   std::to_string(actor.uid) + ")");
        conn->query("SELECT LAST_INSERT_ID()", r);
        id = (r.empty() || r[0].values[0].empty()) ? "0" : r[0].values[0];
        // 双方入会（幂等）
        conn->exec("INSERT IGNORE INTO chat_members(channel_id,user_id) VALUES(" + id + "," +
                   std::to_string(actor.uid) + ")");
        conn->exec("INSERT IGNORE INTO chat_members(channel_id,user_id) VALUES(" + id + "," +
                   peerId + ")");
    }

    std::vector<db::Row> h;
    conn->query("SELECT IFNULL(display_name,account) FROM users WHERE id=" + peerId, h);
    json data;
    data["id"] = id;
    data["kind"] = "direct";
    data["name"] = (!h.empty() && !h[0].values[0].empty()) ? h[0].values[0] : peerId;
    return okReply(data);
}

http::Response LiveHandler::createGroup(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    json body;
    try { body = json::parse(req.body); } catch (...) { return guardErr(400, 400, "invalid json"); }
    std::string name = body.value("name", "");
    if (name.empty()) return guardErr(400, 400, "name required");

    db::Conn* conn = g->conn();
    std::string sql = "INSERT INTO chat_channels(name,kind,owner_id) VALUES('" + name +
                      "','group'," + std::to_string(actor.uid) + ")";
    if (conn->exec(sql) < 0) return guardErr(500, 500, "db insert failed");
    std::vector<db::Row> r;
    conn->query("SELECT LAST_INSERT_ID()", r);
    std::string id = (r.empty() || r[0].values[0].empty()) ? "0" : r[0].values[0];

    json data;
    data["id"] = id;
    data["name"] = name;
    return okReply(data);
}

http::Response LiveHandler::history(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    const std::string channelId = req.queryValue("channelId");
    if (channelId.empty()) return guardErr(400, 400, "channelId required");

    db::Conn* conn = g->conn();
    std::vector<db::Row> rows;
    std::string sql =
        "SELECT m.id,m.sender_id,u.display_name,m.content,m.created_at "
        "FROM chat_messages m LEFT JOIN users u ON u.id=m.sender_id "
        "WHERE m.channel_id='" + channelId + "' ORDER BY m.id ASC";
    conn->query(sql, rows);

    json arr = json::array();
    for (auto& r : rows) {
        const bool mine = (r.values[1] == std::to_string(actor.uid));
        json it;
        it["id"] = r.values[0];
        it["sender"] = r.values[2].empty() ? r.values[1] : r.values[2];
        it["text"] = r.values[3];
        it["mine"] = mine;
        it["time"] = r.values[4];
        arr.push_back(it);
    }
    json data;
    data["channelId"] = channelId;
    data["messages"] = arr;
    return okReply(data);
}

http::Response LiveHandler::sendMessage(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    json body;
    try { body = json::parse(req.body); } catch (...) { return guardErr(400, 400, "invalid json"); }
    const std::string channelId = body.value("channelId", "");
    const std::string content = body.value("content", "");
    if (channelId.empty() || content.empty())
        return guardErr(400, 400, "channelId/content required");

    db::Conn* conn = g->conn();
    std::string sql = "INSERT INTO chat_messages(channel_id,sender_id,content) VALUES('" +
                      channelId + "'," + std::to_string(actor.uid) + ",'" + content + "')";
    if (conn->exec(sql) < 0) return guardErr(500, 500, "db insert failed");

    // 客户端期待后端带回一条“虚拟回复”（以 content 为前缀的回显，但不落库）
    std::string reply = "收到：" + content;
    json data;
    data["ok"] = true;
    data["message"] = reply;
    data["channelId"] = channelId;
    return okReply(data);
}

http::Response LiveHandler::rooms(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    db::Conn* conn = g->conn();
    std::vector<db::Row> rows;
    conn->query("SELECT m.id,m.room_no,m.name,m.host_id,IFNULL(u.display_name,u.account) "
                "FROM meetings m LEFT JOIN users u ON u.id=m.host_id "
                "WHERE m.status='open' ORDER BY m.id DESC LIMIT 200", rows);

    json arr = json::array();
    for (auto& r : rows) {
        // id 字段即房号（客户端用它来进房）
        json it;
        it["id"] = r.values[1];
        it["name"] = r.values[2].empty() ? r.values[1] : r.values[2];
        it["hostName"] = r.values[4];
        std::vector<db::Row> cnt;
        conn->query("SELECT COUNT(*) FROM meeting_members WHERE meeting_id=" + r.values[0], cnt);
        it["members"] = (!cnt.empty() && !cnt[0].values[0].empty()) ? atoi(cnt[0].values[0].c_str()) : 0;
        arr.push_back(it);
    }
    json data;
    data["rooms"] = arr;
    return okReply(data);
}

http::Response LiveHandler::createRoom(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    json body;
    try { body = json::parse(req.body); } catch (...) { return guardErr(400, 400, "invalid json"); }
    std::string name = body.value("name", "会议室");

    db::Conn* conn = g->conn();
    std::string no = genRoomNo(conn);
    std::string sql = "INSERT INTO meetings(room_no,name,host_id,status) VALUES('" + no +
                      "','" + name + "'," + std::to_string(actor.uid) + ",'open')";
    if (conn->exec(sql) < 0) return guardErr(500, 500, "db insert failed");
    std::vector<db::Row> r;
    conn->query("SELECT LAST_INSERT_ID()", r);
    std::string id = (r.empty() || r[0].values[0].empty()) ? "0" : r[0].values[0];
    conn->exec("INSERT INTO meeting_members(meeting_id,user_id) VALUES(" + id + "," +
               std::to_string(actor.uid) + ")");

    json data;
    data["roomName"] = name;
    data["roomNo"] = no;
    data["host"] = actor.account;
    data["isHost"] = true;
    data["members"] = 1;
    return okReply(data);
}

http::Response LiveHandler::enterRoom(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    const std::string roomNo = req.queryValue("roomNo");
    if (roomNo.empty()) return guardErr(400, 400, "roomNo required");

    db::Conn* conn = g->conn();
    std::vector<db::Row> r;
    conn->query("SELECT id,name,host_id FROM meetings WHERE room_no='" + roomNo +
                "' AND status='open'", r);
    if (r.empty()) return guardErr(404, 404, "room not found");
    std::string id = r[0].values[0];
    std::string hostId = r[0].values[2];

    // 加入成员（幂等）
    conn->exec("INSERT IGNORE INTO meeting_members(meeting_id,user_id) VALUES(" + id + "," +
               std::to_string(actor.uid) + ")");

    json data;
    data["roomName"] = r[0].values[1];
    data["roomNo"] = roomNo;
    std::vector<db::Row> h;
    conn->query("SELECT display_name FROM users WHERE id=" + hostId, h);
    data["host"] = (!h.empty() && !h[0].values[0].empty()) ? h[0].values[0] : hostId;
    data["isHost"] = (std::to_string(actor.uid) == hostId);
    std::vector<db::Row> cnt;
    conn->query("SELECT COUNT(*) FROM meeting_members WHERE meeting_id=" + id, cnt);
    data["members"] = (!cnt.empty() && !cnt[0].values[0].empty()) ? atoi(cnt[0].values[0].c_str()) : 0;
    return okReply(data);
}

http::Response LiveHandler::leaveRoom(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    json body;
    try { body = json::parse(req.body); } catch (...) { return guardErr(400, 400, "invalid json"); }
    const std::string roomNo = body.value("roomNo", "");
    db::Conn* conn = g->conn();
    conn->exec("DELETE mm FROM meeting_members mm "
               "JOIN meetings m ON m.id=mm.meeting_id "
               "WHERE m.room_no='" + roomNo + "' AND mm.user_id=" +
               std::to_string(actor.uid));
    json data;
    return okReply(data);
}

http::Response LiveHandler::closeRoom(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    json body;
    try { body = json::parse(req.body); } catch (...) { return guardErr(400, 400, "invalid json"); }
    const std::string roomNo = body.value("roomNo", "");
    db::Conn* conn = g->conn();
    conn->exec("UPDATE meetings SET status='closed' WHERE room_no='" + roomNo +
               "' AND host_id=" + std::to_string(actor.uid));
    conn->exec("DELETE mm FROM meeting_members mm "
               "JOIN meetings m ON m.id=mm.meeting_id WHERE m.room_no='" + roomNo + "'");
    json data;
    return okReply(data);
}

http::Response LiveHandler::renameRoom(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    json body;
    try { body = json::parse(req.body); } catch (...) { return guardErr(400, 400, "invalid json"); }
    const std::string roomNo = body.value("roomNo", "");
    const std::string name = body.value("name", "");
    if (name.empty()) return guardErr(400, 400, "name required");
    db::Conn* conn = g->conn();
    conn->exec("UPDATE meetings SET name='" + name + "' WHERE room_no='" + roomNo + "'");
    json data;
    return okReply(data);
}

}  // namespace evwang