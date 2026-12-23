#include "handler/department_handler.h"

#include <algorithm>
#include <string>

#include <nlohmann/json.hpp>

#include "repository/department_repo.h"
#include "repository/user_repo.h"
#include "util/string.h"

using json = nlohmann::json;

namespace evwang {

std::string DepartmentHandler::pathId(const std::string& pathOnly) {
    const std::string pre = "/api/v1/departments/";
    size_t pos = pathOnly.find(pre);
    if (pos != 0 || pathOnly.size() <= pre.size()) return "";
    std::string rest = pathOnly.substr(pre.size());
    return rest.substr(0, rest.find('/'));
}

void DepartmentHandler::registerRoutes(http::Router& router, Guard* guard) {
    router.add("GET", "/api/v1/departments",
               [guard](const http::Request& r) { return list(r, guard); });
    router.add("GET", "/api/v1/departments/",
               [guard](const http::Request& r) { return detail(r, guard); });
    router.add("POST", "/api/v1/departments",
               [guard](const http::Request& r) { return create(r, guard); });
    router.add("POST", "/api/v1/departments/",
               [guard](const http::Request& r) {
                   std::string p = r.pathOnly;
                   if (p.find("/manager") != std::string::npos)
                       return setManager(r, guard);
                   if (p.find("/member") != std::string::npos)
                       return addMember(r, guard);
                   return guardErr(404, 404, "unknown dept action");
               });
    router.add("PUT", "/api/v1/departments/",
               [guard](const http::Request& r) { return update(r, guard); });
    router.add("DELETE", "/api/v1/departments/",
               [guard](const http::Request& r) {
                   std::string p = r.pathOnly;
                   if (p.find("/member") != std::string::npos)
                       return removeMember(r, guard);
                   return del(r, guard);
               });
}

http::Response DepartmentHandler::list(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    DepartmentRepo repo(*g->conn());
    auto depts = repo.listAll();
    json arr = json::array();
    for (auto& d : depts) {
        auto mgrs = repo.managers(d.id);
        json m = json::array();
        for (auto& mg : mgrs)
            m.push_back(json{{"uid", mg.user_id}, {"account", mg.account},
                             {"display_name", mg.display_name}, {"level", mg.mgr_level}});
        arr.push_back(json{{"id", d.id}, {"parent_id", d.parent_id},
                           {"name", d.name}, {"description", d.description},
                           {"created_by", d.created_by}, {"created_at", d.created_at},
                           {"managers", m}, {"member_count", repo.memberCount(d.id)}});
    }
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = arr;
    return http::Response::ok(j.dump());
}

http::Response DepartmentHandler::detail(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    std::string id = pathId(req.pathOnly);
    if (id.empty()) return guardErr(400, 400, "dept id required");
    int64_t deptId = 0; try { deptId = std::stoll(id); } catch (...) { return guardErr(400, 400, "bad id"); }
    DepartmentRepo repo(*g->conn());
    auto d = repo.findById(deptId);
    if (!d) return guardErr(404, 404, "department not found");
    json m = json::array();
    for (auto& mg : repo.managers(deptId))
        m.push_back(json{{"uid", mg.user_id}, {"account", mg.account},
                         {"display_name", mg.display_name}, {"level", mg.mgr_level}});
    // 成员账号列表
    json mem = json::array();
    std::string mid = "";
    for (auto& mmId : repo.memberIds(deptId)) {
        if (!mid.empty()) mid += ",";
        mid += std::to_string(mmId);
    }
    if (!mid.empty()) {
        UserRepo urepo(*g->conn());
        std::vector<db::Row> rows;
        std::string sql = "SELECT account,display_name FROM users WHERE id IN (" + mid + ")";
        if (g->conn()->query(sql, rows))
            for (auto& r : rows)
                mem.push_back(json{{"account", r.values[0]}, {"display_name", (r.values.size()>1?r.values[1]:"")}});
    }
    json j; j["code"] = 0; j["message"] = "ok";
    j["data"] = json{{"id", d->id}, {"parent_id", d->parent_id},
                     {"name", d->name}, {"description", d->description},
                     {"created_at", d->created_at}, {"managers", m},
                     {"members", mem}, {"member_count", repo.memberCount(deptId)}};
    return http::Response::ok(j.dump());
}

http::Response DepartmentHandler::create(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor)) return guardErr(403, 403, "super admin required");
    json body;
    try { body = json::parse(req.body); } catch (...) { return guardErr(400, 400, "invalid json"); }
    std::string name = str::trim(body.value("name", ""));
    std::string description = body.value("description", "");
    int64_t parentId = body.value("parent_id", (int64_t)0);
    if (name.empty()) return guardErr(400, 400, "name required");
    DepartmentRepo repo(*g->conn());
    // 部门名唯一
    for (auto& d : repo.listAll()) if (d.name == name) return guardErr(409, 409, "department exists");
    if (parentId > 0 && !repo.findById(parentId))
        return guardErr(400, 400, "parent department not found");
    int64_t id = repo.create(name, description, parentId, actor.uid);
    if (id <= 0) return guardErr(500, 500, "create department failed");
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = json{{"id", id}};
    return http::Response::ok(j.dump());
}

http::Response DepartmentHandler::update(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor)) return guardErr(403, 403, "super admin required");
    std::string id = pathId(req.pathOnly);
    if (id.empty()) return guardErr(400, 400, "dept id required");
    int64_t deptId = 0; try { deptId = std::stoll(id); } catch (...) { return guardErr(400, 400, "bad id"); }
    json body;
    try { body = json::parse(req.body); } catch (...) { return guardErr(400, 400, "invalid json"); }
    std::string name = str::trim(body.value("name", ""));
    if (name.empty()) return guardErr(400, 400, "name required");
    int64_t parentId = body.value("parent_id", (int64_t)0);
    DepartmentRepo repo(*g->conn());
    if (parentId == deptId) return guardErr(400, 400, "cannot be its own parent");
    if (parentId > 0 && !repo.findById(parentId))
        return guardErr(400, 400, "parent department not found");
    // 防止循环：新父部门不能是自己的后代
    if (parentId > 0) {
        auto all = repo.listAll();
        int64_t cur = parentId;
        while (cur > 0) {
            if (cur == deptId) return guardErr(400, 400, "circular parent");
            auto it = std::find_if(all.begin(), all.end(),
                                   [cur](const DepartmentRecord& x) { return x.id == cur; });
            if (it == all.end()) break;
            cur = it->parent_id;
        }
    }
    if (!repo.update(deptId, name, body.value("description", ""), parentId))
        return guardErr(500, 500, "update failed");
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

http::Response DepartmentHandler::del(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor)) return guardErr(403, 403, "super admin required");
    std::string id = pathId(req.pathOnly);
    if (id.empty()) return guardErr(400, 400, "dept id required");
    int64_t deptId = 0; try { deptId = std::stoll(id); } catch (...) { return guardErr(400, 400, "bad id"); }
    DepartmentRepo repo(*g->conn());
    if (!repo.remove(deptId)) return guardErr(500, 500, "delete failed");
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

// 设置某一档管理员：body { user_account, level }
http::Response DepartmentHandler::setManager(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor)) return guardErr(403, 403, "super admin required");
    std::string id = pathId(req.pathOnly);
    if (id.empty()) return guardErr(400, 400, "dept id required");
    int64_t deptId = 0; try { deptId = std::stoll(id); } catch (...) { return guardErr(400, 400, "bad id"); }
    json body;
    try { body = json::parse(req.body); } catch (...) { return guardErr(400, 400, "invalid json"); }
    int level = body.value("level", 1);
    if (level < 1 || level > 3) return guardErr(400, 400, "level must be 1..3");
    int64_t userId = 0;
    std::string account = str::trim(body.value("user_account", ""));
    if (!account.empty()) {
        UserRepo urepo(*g->conn());
        auto u = urepo.findByAccount(account);
        if (!u) return guardErr(400, 400, "user not found");
        userId = u->id;
    }
    DepartmentRepo repo(*g->conn());
    if (!repo.setManager(deptId, userId, level))
        return guardErr(500, 500, "set manager failed");
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

http::Response DepartmentHandler::addMember(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor)) return guardErr(403, 403, "super admin required");
    std::string id = pathId(req.pathOnly);
    if (id.empty()) return guardErr(400, 400, "dept id required");
    int64_t deptId = 0; try { deptId = std::stoll(id); } catch (...) { return guardErr(400, 400, "bad id"); }
    json body;
    try { body = json::parse(req.body); } catch (...) { return guardErr(400, 400, "invalid json"); }
    std::string account = str::trim(body.value("user_account", ""));
    if (account.empty()) return guardErr(400, 400, "user_account required");
    UserRepo urepo(*g->conn());
    auto u = urepo.findByAccount(account);
    if (!u) return guardErr(400, 400, "user not found");
    DepartmentRepo repo(*g->conn());
    if (!repo.addMember(deptId, u->id)) return guardErr(500, 500, "add member failed");
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

http::Response DepartmentHandler::removeMember(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor)) return guardErr(403, 403, "super admin required");
    std::string id = pathId(req.pathOnly);
    if (id.empty()) return guardErr(400, 400, "dept id required");
    int64_t deptId = 0; try { deptId = std::stoll(id); } catch (...) { return guardErr(400, 400, "bad id"); }
    json body;
    try { body = json::parse(req.body); } catch (...) { return guardErr(400, 400, "invalid json"); }
    std::string account = str::trim(body.value("user_account", ""));
    if (account.empty()) return guardErr(400, 400, "user_account required");
    UserRepo urepo(*g->conn());
    auto u = urepo.findByAccount(account);
    if (!u) return guardErr(400, 400, "user not found");
    DepartmentRepo repo(*g->conn());
    if (!repo.removeMember(deptId, u->id)) return guardErr(500, 500, "remove member failed");
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

}  // namespace evwang