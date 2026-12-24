#include "handler/user_handler.h"

#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

#include <nlohmann/json.hpp>

#include "auth/password.h"
#include "db/db_util.h"
#include "db/engine.h"
#include "repository/user_repo.h"
#include "util/string.h"
#include "util/log.h"
#include <string>
#include <map>

using json = nlohmann::json;

namespace evwang {

namespace {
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

namespace fs = std::filesystem;

std::string avatarRoot(const Config& cfg) { return cfg.data_root + "/res/avatars"; }

std::string avatarContentType(const std::string& name) {
    std::string lower = name;
    for (auto& c : lower) c = (char)std::tolower((unsigned char)c);
    if (lower.find(".png") != std::string::npos) return "image/png";
    if (lower.find(".jpg") != std::string::npos || lower.find(".jpeg") != std::string::npos) return "image/jpeg";
    if (lower.find(".gif") != std::string::npos) return "image/gif";
    if (lower.find(".webp") != std::string::npos) return "image/webp";
    return "image/png";
}

// 从文件名提取扩展名（小写，含点）；非法返回空串
std::string avatarExt(const std::string& filename) {
    std::string lower = filename;
    for (auto& c : lower) c = (char)std::tolower((unsigned char)c);
    static const std::string ok[] = {".png", ".jpg", ".jpeg", ".gif", ".webp"};
    for (const auto& e : ok) {
        if (lower.size() >= e.size() && lower.compare(lower.size() - e.size(), e.size(), e) == 0)
            return e;
    }
    return "";
}

// 可供「新建项目」选择的协同管理员候选：内部账号且（超管 或 大等级 ≥4）
http::Response managers(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->internalOnly(actor)) return guardErr(403, 403, "internal only");

    std::vector<db::Row> rows;
    std::string sql =
        "SELECT id,account,display_name,email,phone,"
        "global_role,affiliation,main_level,sub_rank,points,appointed_by,status,created_at,updated_at "
        "FROM users WHERE status='enabled' AND affiliation='internal' "
        "AND (global_role='super_admin' OR main_level>=4) "
        "ORDER BY main_level DESC, sub_rank DESC, id ASC";
    if (!g->conn()->query(sql, rows)) return guardErr(500, 500, "db query failed");

    json arr = json::array();
    for (auto& r : rows) {
        UserRecord u;
        if (r.values.size() >= 14) {
            u.id = std::stoll(r.values[0]); u.account = r.values[1];
            u.display_name = r.values[2]; u.email = r.values[3]; u.phone = r.values[4];
            u.global_role = r.values[5]; u.affiliation = r.values[6];
            u.main_level = std::atoi(r.values[7].c_str());
            u.sub_rank = std::atoi(r.values[8].c_str());
            u.points = r.values[9].empty() ? 0 : std::stoll(r.values[9]);
            u.appointed_by = r.values[10].empty() ? 0 : std::stoll(r.values[10]);
            u.status = r.values[11]; u.created_at = r.values[12];
        }
        arr.push_back(userJson(u));
    }
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = arr;
    return http::Response::ok(j.dump());
}
}  // namespace

void UserHandler::registerRoutes(http::Router& router, Guard* guard) {
    // 自助资料维护（用户名/显示名）；密码/注册体系已废弃
    router.add("PUT", "/api/v1/me/profile",
               [guard](const http::Request& r) { return updateProfile(r, guard); });
    // 头像上传/读取
    router.add("POST", "/api/v1/me/avatar",
               [guard](const http::Request& r) { return uploadAvatar(r, guard); });
    router.add("GET", "/api/v1/users/avatar",
               [guard](const http::Request& r) { return avatarImage(r, guard); });
    router.add("GET", "/api/v1/users",
               [guard](const http::Request& r) { return list(r, guard); });
    router.add("GET", "/api/v1/users/basic",
               [guard](const http::Request& r) { return basic(r, guard); });
    router.add("POST", "/api/v1/users", [guard](const http::Request& r) {
        return createByAdmin(r, guard);
    });
    router.add("PUT", "/api/v1/users/", [guard](const http::Request& r) {
        return update(r, guard);
    });
    router.add("DELETE", "/api/v1/users/", [guard](const http::Request& r) {
        return del(r, guard);
    });
    router.add("POST", "/api/v1/users/grant-points",
               [guard](const http::Request& r) { return grantPoints(r, guard); });
    router.add("GET", "/api/v1/users/points-history",
               [guard](const http::Request& r) { return pointsHistory(r, guard); });
    router.add("POST", "/api/v1/users/", [guard](const http::Request& r) {
        // 动态动作（approve/enable/disable/status）在 handler 内按 path 分发
        std::string p = r.pathOnly;
        if (p.find("/approve") != std::string::npos) return approve(r, guard);
        if (p.find("/enable") != std::string::npos ||
            p.find("/disable") != std::string::npos) return setStatus(r, guard);
        return guardErr(404, 404, "unknown user action");
    });
    router.add("GET", "/api/v1/users/", [guard](const http::Request& r) {
        if (r.pathOnly.find("/managers") != std::string::npos) {
            return managers(r, guard);
        }
        return detail(r, guard);
    });
}

// 取路径中 /api/v1/users/{id} 的 id
static std::string pathId(const std::string& pathOnly) {
    std::string p = pathOnly;
    const std::string pre = "/api/v1/users/";
    size_t pos = p.find(pre);
    if (pos != 0) return "";
    std::string rest = p.substr(pre.size());
    return str::split(rest, '/')[0];
}

// 自助资料维护：修改用户名/显示名（登录已无密码，注册/密码接口已废弃）
http::Response UserHandler::updateProfile(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    json body;
    try {
        body = json::parse(req.body);
    } catch (...) {
        return guardErr(400, 400, "invalid json");
    }
    std::string display = str::trim(body.value("display_name", ""));
    std::string phone = str::trim(body.value("phone", ""));
    std::string newAccount = str::trim(body.value("account", ""));

    UserRepo users(*g->conn());
    auto me = users.findById(actor.uid);
    if (!me) return guardErr(404, 404, "user not found");

    std::string newDisplay = display.empty() ? me->display_name : display;
    std::string newPhone = phone.empty() ? me->phone : phone;
    if (newDisplay.empty() || newDisplay.size() > 64)
        return guardErr(400, 400, "invalid display name");
    if (newPhone.size() > 20)
        return guardErr(400, 400, "invalid phone");

    // 名字系统内唯一：改名时若与他人重名则拒绝
    if (newDisplay != me->display_name) {
        auto dup = users.findByDisplay(newDisplay);
        if (dup && dup->id != me->id)
            return guardErr(409, 409, "display name already exists");
    }

    // ID（account）可改且唯一：与他人重复则拒绝；改后级联更新邮件 from/to 引用
    bool accountChanged = !newAccount.empty() && newAccount != me->account;
    if (accountChanged) {
        if (newAccount.size() < 2 || newAccount.size() > 32)
            return guardErr(400, 400, "ID 长度需为 2~32 字符");
        auto dupAcc = users.findByAccount(newAccount);
        if (dupAcc && dupAcc->id != me->id)
            return guardErr(409, 409, "ID 已被占用");
        std::string escOld = db::escape(g->conn()->raw(), me->account);
        std::string escNew = db::escape(g->conn()->raw(), newAccount);
        // 级联更新邮件表里所有按 account 字符串的引用
        g->conn()->exec("UPDATE mails SET from_user='" + escNew +
                        "' WHERE from_user='" + escOld + "'");
        g->conn()->exec("UPDATE mails SET to_user='" + escNew +
                        "' WHERE to_user='" + escOld + "'");
    }

    if (!users.updateProfile(actor.uid, newDisplay, newPhone))
        return guardErr(500, 500, "update failed");

    if (accountChanged) {
        std::string escNew = db::escape(g->conn()->raw(), newAccount);
        if (g->conn()->exec("UPDATE users SET account='" + escNew +
                            "' WHERE id=" + std::to_string(actor.uid)) < 0)
            return guardErr(500, 500, "account update failed");
    }

    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

// 上传/更新头像（当前登录用户，文件名为 <uid>.<ext>）
http::Response UserHandler::uploadAvatar(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (req.body.empty()) return guardErr(400, 400, "头像内容为空");

    std::string filename = str::trim(req.queryValue("filename"));
    std::string ext = avatarExt(filename);
    if (ext.empty()) return guardErr(400, 400, "仅支持 png/jpg/jpeg/gif/webp 图片");

    std::string avatarName = std::to_string(actor.uid) + ext;
    fs::path root = avatarRoot(*g->cfg());
    std::error_code ec;
    fs::create_directories(root, ec);
    fs::path dest = root / avatarName;
    {
        std::ofstream out(dest, std::ios::binary | std::ios::trunc);
        out.write(req.body.data(), (std::streamsize)req.body.size());
        if (!out) return guardErr(500, 500, "写入头像失败");
    }

    UserRepo users(*g->conn());
    if (!users.setAvatar(actor.uid, avatarName))
        return guardErr(500, 500, "更新头像失败");

    json j; j["code"] = 0; j["message"] = "ok";
    j["data"] = json{{"avatar", avatarName}};
    return http::Response::ok(j.dump());
}

// 读取头像（公开，通过 id 访问）
http::Response UserHandler::avatarImage(const http::Request& req, Guard* g) {
    std::string idStr = str::trim(req.queryValue("id"));
    int64_t uid = 0;
    try { uid = std::stoll(idStr); } catch (...) { return guardErr(400, 400, "bad id"); }
    if (uid <= 0) return guardErr(400, 400, "bad id");

    UserRepo users(*g->conn());
    auto u = users.findById(uid);
    if (!u || u->avatar.empty()) return guardErr(404, 404, "no avatar");

    // 仅取文件名，防止路径逃逸
    std::string name = fs::path(u->avatar).filename().string();
    fs::path src = fs::path(avatarRoot(*g->cfg())) / name;
    std::ifstream in(src, std::ios::binary);
    if (!in) return guardErr(404, 404, "avatar missing");
    std::stringstream ss; ss << in.rdbuf();

    http::Response resp;
    resp.status = 200;
    resp.content_type = avatarContentType(name);
    resp.body = ss.str();
    resp.setHeader("Content-Disposition", "inline; filename=\"" + name + "\"");
    return resp;
}

// 4 级及以上手动为他人添加/扣减点数（含外部人员普调）
http::Response UserHandler::grantPoints(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    // 4 级及以上可手动调整点数（超管全权）
    if (!g->isSuperAdmin(actor) && !g->requireLevel(actor, 4))
        return guardErr(403, 403, "等级 4 及以上可手动调整点数");

    json body;
    try { body = json::parse(req.body); } catch (...) { return guardErr(400, 400, "invalid json"); }
    std::string account = str::trim(body.value("account", ""));
    int64_t delta = body.value("delta", int64_t{0});
    std::string reason = str::trim(body.value("reason", ""));
    if (account.empty()) return guardErr(400, 400, "account required");
    if (delta == 0) return guardErr(400, 400, "delta must be non-zero");

    UserRepo users(*g->conn());
    auto target = users.findByAccount(account);
    if (!target) return guardErr(404, 404, "user not found");
    if (!users.addPoints(target->id, delta)) return guardErr(500, 500, "update points failed");

    auto after = users.findByAccount(account);
    int64_t balanceAfter = after ? after->points : (target->points + delta);

    // 防御性确保 points_log 表结构正确
    {
        auto t = db::Engine::instance().table("points_log");
        bool needRecreate = !t;
        if (t) {
            bool hasDelta = false, hasBalance = false, hasReason = false;
            for (auto& c : t->cols) {
                if (c.name == "delta") hasDelta = true;
                if (c.name == "balance_after") hasBalance = true;
                if (c.name == "reason") hasReason = true;
            }
            if (!hasDelta || !hasBalance || !hasReason) needRecreate = true;
        }
        if (needRecreate) {
            db::Engine::instance().dropTable("points_log");
            std::vector<db::ColumnDef> cols;
            db::ColumnDef idc; idc.name = "id"; idc.auto_incr = true; idc.not_null = true;
            db::ColumnDef uidc; uidc.name = "user_id"; uidc.not_null = true;
            db::ColumnDef acc; acc.name = "account"; acc.has_default = true; acc.default_ = "''";
            db::ColumnDef dl; dl.name = "delta"; dl.not_null = true;
            db::ColumnDef bal; bal.name = "balance_after"; bal.has_default = true; bal.default_ = "0";
            db::ColumnDef rsn; rsn.name = "reason"; rsn.has_default = true; rsn.default_ = "''";
            db::ColumnDef aid; aid.name = "actor_id"; aid.has_default = true; aid.default_ = "0";
            db::ColumnDef cts; cts.name = "created_at";
            cols.push_back(idc); cols.push_back(uidc); cols.push_back(acc);
            cols.push_back(dl); cols.push_back(bal); cols.push_back(rsn);
            cols.push_back(aid); cols.push_back(cts);
            db::Engine::instance().createTable("points_log", cols);
            log::info("points_log table recreated via Engine API in grantPoints");
        }
    }

    // 写入点数变动历史
    std::string escAcc = db::escape(g->conn()->raw(), account);
    std::string escReason = db::escape(g->conn()->raw(), reason.empty() ? "手动调整" : reason);
    std::string insertSql = "INSERT INTO points_log(user_id,account,delta,balance_after,reason,actor_id) VALUES("
                    + std::to_string(target->id) + ",'" + escAcc + "',"
                    + std::to_string(delta) + "," + std::to_string(balanceAfter) + ",'"
                    + escReason + "'," + std::to_string(actor.uid) + ")";
    log::info("grantPoints INSERT: " + insertSql);
    int logRet = g->conn()->exec(insertSql);
    log::info("grantPoints INSERT result: " + std::to_string(logRet) + " err=[" + g->conn()->err() + "]");
    if (logRet < 0) {
        log::error("points_log insert failed: " + g->conn()->err());
    }

    // 验证：立刻查一下 points_log 总行数
    {
        std::vector<db::Row> verify;
        g->conn()->query("SELECT COUNT(*) FROM points_log", verify);
        if (!verify.empty() && !verify[0].values.empty()) {
            log::info("grantPoints verify: points_log total rows = " + verify[0].values[0]);
        }
    }

    json j; j["code"] = 0; j["message"] = "ok";
    j["data"] = json{{"account", account}, {"delta", delta}, {"points", balanceAfter}};
    return http::Response::ok(j.dump());
}

http::Response UserHandler::pointsHistory(const http::Request& req, Guard* g) {
    try {
        Actor actor;
        if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
        if (!g->isSuperAdmin(actor) && !g->requireLevel(actor, 4))
            return guardErr(403, 403, "forbidden");

        std::string account = str::trim(req.queryValue("account"));
        if (account.empty()) return guardErr(400, 400, "account required");

        UserRepo users(*g->conn());
        auto target = users.findByAccount(account);
        if (!target) return guardErr(404, 404, "user not found");

        // 防御性确保 points_log 表结构正确（旧库可能用 MySQL 方言建错列）
        {
            auto t = db::Engine::instance().table("points_log");
            bool needRecreate = !t;
            if (t) {
                bool hasDelta = false, hasBalance = false, hasReason = false;
                for (auto& c : t->cols) {
                    if (c.name == "delta") hasDelta = true;
                    if (c.name == "balance_after") hasBalance = true;
                    if (c.name == "reason") hasReason = true;
                }
                if (!hasDelta || !hasBalance || !hasReason) needRecreate = true;
            }
            if (needRecreate) {
                db::Engine::instance().dropTable("points_log");
                std::vector<db::ColumnDef> cols;
                db::ColumnDef idc; idc.name = "id"; idc.auto_incr = true; idc.not_null = true;
                db::ColumnDef uidc; uidc.name = "user_id"; uidc.not_null = true;
                db::ColumnDef acc; acc.name = "account"; acc.has_default = true; acc.default_ = "''";
                db::ColumnDef dl; dl.name = "delta"; dl.not_null = true;
                db::ColumnDef bal; bal.name = "balance_after"; bal.has_default = true; bal.default_ = "0";
                db::ColumnDef rsn; rsn.name = "reason"; rsn.has_default = true; rsn.default_ = "''";
                db::ColumnDef aid; aid.name = "actor_id"; aid.has_default = true; aid.default_ = "0";
                db::ColumnDef cts; cts.name = "created_at";
                cols.push_back(idc); cols.push_back(uidc); cols.push_back(acc);
                cols.push_back(dl); cols.push_back(bal); cols.push_back(rsn);
                cols.push_back(aid); cols.push_back(cts);
                db::Engine::instance().createTable("points_log", cols);
                log::info("points_log table recreated via Engine API");
            }
        }

        std::string sql =
            "SELECT delta,balance_after,reason,actor_id,created_at FROM points_log "
            "WHERE user_id=" + std::to_string(target->id) +
            " ORDER BY created_at ASC LIMIT 500";
        std::vector<db::Row> rows;
        if (!g->conn()->query(sql, rows))
            return guardErr(500, 500, "points_log query failed: " + g->conn()->err());

        auto safeLL = [](const std::string& s) -> int64_t {
            if (s.empty()) return 0;
            try { return std::stoll(s); } catch (...) { return 0; }
        };

        json arr = json::array();
        for (auto& r : rows) {
            json e;
            e["delta"] = r.values.size() > 0 ? safeLL(r.values[0]) : 0;
            e["balance_after"] = r.values.size() > 1 ? safeLL(r.values[1]) : 0;
            e["reason"] = r.values.size() > 2 ? r.values[2] : "";
            e["actor_id"] = r.values.size() > 3 ? safeLL(r.values[3]) : 0;
            e["created_at"] = r.values.size() > 4 ? r.values[4] : "";
            arr.push_back(std::move(e));
        }

        log::info("points-history: account=" + account + " user_id=" +
                  std::to_string(target->id) + " points=" + std::to_string(target->points) +
                  " records=" + std::to_string(rows.size()));

        json j; j["code"] = 0; j["message"] = "ok";
        j["data"] = json{{"account", account}, {"current_points", target->points},
                         {"records", std::move(arr)}};
        return http::Response::ok(j.dump());
    } catch (const std::exception& ex) {
        log::error("pointsHistory exception: " + std::string(ex.what()));
        return guardErr(500, 500, "pointsHistory error: " + std::string(ex.what()));
    } catch (...) {
        log::error("pointsHistory unknown exception");
        return guardErr(500, 500, "pointsHistory unknown error");
    }
}

http::Response UserHandler::list(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    // 人员管理：4/5/6 可查看并审核；超管全权
    if (!g->isSuperAdmin(actor) && !g->requireLevel(actor, 4))
        return guardErr(403, 403, "forbidden");

    std::string kw = req.queryValue("q");
    std::string sql =
        "SELECT id,account,display_name,password_hash,email,phone,"
        "global_role,affiliation,main_level,sub_rank,points,appointed_by,status,created_at,updated_at,avatar FROM users WHERE 1=1";
    if (!kw.empty())
        sql += " AND (account LIKE '%" + db::escape(g->conn()->raw(), kw) +
               "%' OR display_name LIKE '%" + db::escape(g->conn()->raw(), kw) + "%')";
    sql += " ORDER BY main_level DESC, sub_rank DESC, id ASC LIMIT 500";

    std::vector<db::Row> rows;
    if (!g->conn()->query(sql, rows))
        return guardErr(500, 500, "db query failed");

    // 聚合所有用户的部门归属（uid -> [{id,name}]）
    std::map<int64_t, std::vector<std::pair<int64_t, std::string>>> uidDepts;
    {
        std::vector<db::Row> dr;
        std::string dsql =
            "SELECT dm.user_id,d.id,d.name FROM department_members dm "
            "JOIN departments d ON d.id=dm.dept_id";
        if (g->conn()->query(dsql, dr)) {
            for (auto& rrow : dr) {
                if (rrow.values.size() >= 3)
                    uidDepts[std::stoll(rrow.values[0])].push_back(
                        {std::stoll(rrow.values[1]), rrow.values[2]});
            }
        }
    }

    json arr = json::array();
    for (auto& r : rows) {
        UserRecord u;
        if (r.values.size() >= 15) {
            u.id = std::stoll(r.values[0]); u.account = r.values[1];
            u.display_name = r.values[2]; u.password_hash = r.values[3];
            u.email = r.values[4]; u.phone = r.values[5];
            u.global_role = r.values[6]; u.affiliation = r.values[7];
            u.main_level = std::atoi(r.values[8].c_str());
            u.sub_rank = std::atoi(r.values[9].c_str());
            u.points = r.values[10].empty() ? 0 : std::stoll(r.values[10]);
            u.appointed_by = r.values[11].empty() ? 0 : std::stoll(r.values[11]);
            u.status = r.values[12]; u.created_at = r.values[13];
            u.avatar = r.values.size() > 15 ? r.values[15] : "";
        }
        json jj = userJson(u);
        json ud = json::array();
        for (auto& pr : uidDepts[u.id])
            ud.push_back(json{{"id", pr.first}, {"name", pr.second}});
        jj["departments"] = ud;
        arr.push_back(jj);
    }
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = arr;
    return http::Response::ok(j.dump());
}

// 轻量用户搜索：任意登录用户可用，用于添加成员时下拉选择
http::Response UserHandler::basic(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    std::string kw = req.queryValue("q");
    std::string sql =
        "SELECT id,account,display_name FROM users "
        "WHERE status='enabled' AND affiliation='internal'";
    if (!kw.empty())
        sql += " AND (account LIKE '%" + db::escape(g->conn()->raw(), kw) +
               "%' OR display_name LIKE '%" + db::escape(g->conn()->raw(), kw) +
               "%')";
    sql += " ORDER BY id ASC LIMIT 20";
    std::vector<db::Row> rows;
    if (!g->conn()->query(sql, rows))
        return guardErr(500, 500, "db query failed");
    json arr = json::array();
    for (auto& r : rows) {
        if (r.values.size() < 3) continue;
        arr.push_back(json{{"id", std::stoll(r.values[0])},
                           {"account", r.values[1]},
                           {"display_name", r.values[2]}});
    }
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = arr;
    return http::Response::ok(j.dump());
}

http::Response UserHandler::detail(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    std::string id = pathId(req.pathOnly);
    UserRepo users(*g->conn());
    auto u = users.findById(std::stoll(id));
    if (!u) return guardErr(404, 404, "user not found");
    if (actor.uid != u->id && !g->isSuperAdmin(actor))
        return guardErr(403, 403, "forbidden");
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = userJson(*u);
    return http::Response::ok(j.dump());
}

http::Response UserHandler::createByAdmin(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    // 任命人事：需 4/5/6 级（超管恒通过）；5 只能由 6 任命、只能任命低于自己
    // 内部账号只能由 4/5/6 添加
    if (!g->requireLevel(actor, 4))
        return guardErr(403, 403, "level>=4 required to add accounts");

    json body;
    try {
        body = json::parse(req.body);
    } catch (...) {
        return guardErr(400, 400, "invalid json");
    }
    std::string account = str::trim(body.value("account", ""));
    std::string password = body.value("password", "");
    std::string display = body.value("display_name", account);
    std::string phone = str::trim(body.value("phone", ""));
    if (account.empty() || password.empty() || phone.empty())
        return guardErr(400, 400, "account, password and phone are required");
    if (auth::passwordWeak(password))
        return guardErr(400, 400, "weak password");

    UserRepo users(*g->conn());
    if (users.findByAccount(account))
        return guardErr(409, 409, "account exists");

    // 职级目标：来自 body，外部=0，内部缺省 2
    int targetLevel = body.value("main_level", -1);
    std::string affiliation = body.value("affiliation", "internal") == "external"
                                  ? "external" : "internal";
    if (targetLevel < 0)
        targetLevel = affiliation == "external" ? 0 : 2;
    if (!g->canAppoint(actor, targetLevel))
        return guardErr(403, 403, "cannot appoint to this level (5 only by 6)");
    // 内部账号默认不可被任命为外部，反之同理由调用方决定
    if (targetLevel == 0) affiliation = "external";
    if (affiliation == "external") targetLevel = 0;

    UserRecord u;
    u.account = account;
    u.display_name = display;
    u.phone = phone;
    u.password_hash = auth::hashPassword(password);
    u.email = str::trim(body.value("email", ""));
    u.global_role = "normal";
    // 超管任命 6 级（董事长）时，账号即为超级管理员
    if (g->canAppoint(actor, 6) && targetLevel >= 6 &&
        body.value("global_role", "") == "super_admin")
        u.global_role = "super_admin";
    u.affiliation = affiliation;
    u.main_level = targetLevel;
    u.sub_rank = std::max(1, std::min(3, body.value("sub_rank", 1)));
    // 5、6 级无子等级
    if (u.main_level >= 5 || u.main_level == 0) u.sub_rank = 1;
    u.appointed_by = actor.uid;
    // 内部账号初始为待审核(pending)，由高一级审核通过后方可登录；外部账号直接生效
    u.status = affiliation == "external" ? "enabled" : "pending";
    int64_t id = users.create(u);
    if (id <= 0) return guardErr(500, 500, "create failed");

    json j; j["code"] = 0; j["message"] = "ok";
    UserRecord n = u; n.id = id;
    j["data"] = userJson(n);
    return http::Response::ok(j.dump());
}

http::Response UserHandler::update(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    std::string id = pathId(req.pathOnly);
    int64_t uid = std::stoll(id);
    bool self = actor.uid == uid;

    json body;
    try {
        body = json::parse(req.body);
    } catch (...) {
        return guardErr(400, 400, "invalid json");
    }
    std::string display = body.value("display_name", "");
    std::string phone = body.value("phone", "");
    std::string role = body.value("global_role", "");
    std::string status = body.value("status", "");
    int main_level = body.value("main_level", -1);
    int sub_rank = body.value("sub_rank", -1);
    std::string aff = body.value("affiliation", "");

    // 若涉及改别人信息或改职级 => 需 4/5/6 级（超管恒通过）
    if ((!self || sub_rank >= 0) && !g->requireLevel(actor, 4))
        return guardErr(403, 403, "forbidden: level>=4 required to modify");

    UserRepo users(*g->conn());
    auto target = users.findById(uid);
    if (!target) return guardErr(404, 404, "user not found");

    // 任命链校验：目标主级若是 5 及以上，只能由 6（超管）任命
    if (main_level >= 0 && !g->canAppoint(actor, main_level))
        return guardErr(403, 403, "cannot appoint to this level (5 only by 6)");

    // 只有超管能授予/回收“董事长(super_admin)”超管身份
    if (!role.empty() && !g->isSuperAdmin(actor) && role != target->global_role)
        return guardErr(403, 403, "only super admin can change global role");
    if (role == "super_admin" && !g->canAppoint(actor, 6))
        return guardErr(403, 403, "only super admin can appoint chairman");

    // 归属/职级联动：外部强制 0 级；0 级强制外部；
    // 超管可自由在内外之间切换；非超管对“转成外部”保持兼容（收窄为 0 级）
    if (g->isSuperAdmin(actor)) {
        // 超管可自由任命任意等级与归属；选择外部则固定 0 级
        if (aff == "external") { main_level = 0; }
        else if (target->affiliation == "external" && aff.empty()) {
            // 未显式改归属时，保持其原有外部状态
            main_level = 0; aff = "external";
        }
        if (main_level == 0) aff = "external";
    } else {
        if (aff == "external" || target->affiliation == "external") {
            main_level = 0; aff = "external";
        }
        if (main_level == 0) aff = "external";
    }
    if (main_level < 0) main_level = target->main_level;
    // 5、6 级无子等级，统一按 1 处理；仅 1-4 级可保留子等级
    if (main_level >= 5 || main_level == 0) sub_rank = 1;
    else if (sub_rank < 0) sub_rank = target->sub_rank;
    if (sub_rank < 1) sub_rank = 1; if (sub_rank > 3) sub_rank = 3;

    if (!users.update(uid, display, phone, role, aff, main_level, sub_rank,
                      actor.uid, status))
        return guardErr(500, 500, "update failed");
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

http::Response UserHandler::del(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor)) return guardErr(403, 403, "forbidden");
    std::string id = pathId(req.pathOnly);
    std::string sql = "UPDATE users SET status='disabled' WHERE id=" +
                      db::quoteInt(id) + " AND id<>" + std::to_string(actor.uid);
    if (g->conn()->exec(sql) < 0) return guardErr(500, 500, "delete failed");
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

http::Response UserHandler::setStatus(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor)) return guardErr(403, 403, "forbidden");
    std::string id = pathId(req.pathOnly);
    std::string status =
        req.pathOnly.find("/enable") != std::string::npos ? "enabled" : "disabled";
    std::string sql = "UPDATE users SET status='" + status + "' WHERE id=" +
                      db::quoteInt(id) + " AND id<>" + std::to_string(actor.uid);
    if (g->conn()->exec(sql) < 0) return guardErr(500, 500, "update failed");
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

http::Response UserHandler::approve(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    json body;
    try {
        body = json::parse(req.body);
    } catch (...) {
        return guardErr(400, 400, "invalid json");
    }
    int64_t uid = body.value("user_id", 0);
    bool pass = body.value("approve", true);
    if (!uid) return guardErr(400, 400, "user_id required");
    // 仅内部账号需要审核
    UserRepo users(*g->conn());
    auto target = users.findById(uid);
    if (!target) return guardErr(404, 404, "user not found");
    if (target->affiliation != "internal")
        return guardErr(400, 400, "external account needs no approval");
    if (target->status != "pending")
        return guardErr(400, 400, "account is not pending");

    // 高一级审核：审核者 level 必须高于 创建者(添加者) 的主级；超管恒通过
    if (!g->isSuperAdmin(actor)) {
        if (actor.main_level < 4) return guardErr(403, 403, "level>=4 required to review");
        int64_t creatorId = target->appointed_by;
        if (creatorId > 0) {
            auto creator = users.findById(creatorId);
            if (creator && creator->global_role == "super_admin")
                return guardErr(403, 403, "only super admin can approve this account");
            if (creator && actor.main_level <= creator->main_level)
                return guardErr(403, 403, "you must be a higher level than the creator to approve");
        }
    }

    if (!users.setStatus(uid, pass ? "enabled" : "disabled"))
        return guardErr(500, 500, "update failed");
    log::info(std::string("user ") + target->account + "(" + std::to_string(uid) + ") " +
                 (pass ? "approved" : "rejected") + " by " + actor.account);
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

}  // namespace evwang