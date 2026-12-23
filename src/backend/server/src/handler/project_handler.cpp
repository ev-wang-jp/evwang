#include "handler/project_handler.h"

#include <filesystem>
#include <fstream>
#include <mutex>

#include <nlohmann/json.hpp>

#include "util/log.h"
#include "util/string.h"
#include "util/time.h"

using json = nlohmann::json;

namespace evwang {

namespace fs = std::filesystem;

namespace {

std::mutex& appsMutex() { static std::mutex m; return m; }

// ---------- 项目管理（数据源，自营项目亦由此读取） ----------
std::string projectsPath(const Config& cfg) { return cfg.data_root + "/res/projects.json"; }

json defaultProjects() {
    return json{{"projects", json::array()}, {"next_id", 1}};
}

json loadProjects(const Config& cfg) {
    std::lock_guard<std::mutex> lk(appsMutex());
    std::ifstream in(projectsPath(cfg));
    if (!in) return defaultProjects();
    try {
        json j;
        in >> j;
        if (!j.contains("projects") || !j["projects"].is_array())
            return defaultProjects();
        if (!j.contains("next_id") || !j["next_id"].is_number_integer())
            j["next_id"] = 1;
        return j;
    } catch (...) {
        return defaultProjects();
    }
}

bool saveProjects(const Config& cfg, const json& j) {
    std::lock_guard<std::mutex> lk(appsMutex());
    std::error_code ec;
    fs::create_directories(fs::path(projectsPath(cfg)).parent_path(), ec);
    std::ofstream out(projectsPath(cfg), std::ios::trunc);
    if (!out) return false;
    out << j.dump(2);
    return true;
}

// 从 /api/v1/projects/<id>[/members] 提取项目 id
std::string projectIdOf(const http::Request& req) {
    const std::string pre = "/api/v1/projects/";
    if (req.pathOnly.rfind(pre, 0) != 0) return "";
    std::string rest = req.pathOnly.substr(pre.size());
    auto slash = rest.find('/');
    return rest.substr(0, slash);
}

// 内部成员且达到指定主级（超管恒通过）
bool requireProjectLevel(const http::Request& req, Guard* g, Actor& actor, int minLevel) {
    if (!g->resolve(req, actor)) return false;
    if (!g->internalOnly(actor)) return false;
    if (!g->requireLevel(actor, minLevel)) return false;
    return true;
}

// 将项目管理项目映射为自营项目公开结构（仅暴露介绍/版本/下载所需字段）
json selfAppOf(const json& p) {
    std::string slug = std::to_string(p.value("id", (int64_t)0));
    std::string version = p.value("version", "");
    json a;
    a["slug"] = slug;
    a["name"] = p.value("name", "");
    a["desc"] = p.value("desc", "");
    a["version"] = version;
    a["time"] = p.value("updated_at", "");
    // 下载路径沿用静态托管约定：<static_root>/apps/<id>/<id>-v<version>.tar.gz
    a["path"] = version.empty() ? "" : ("/apps/" + slug + "/" + slug + "-v" + version + ".tar.gz");
    return a;
}

// 项目管理字段：名称/重要性/成员/版本/介绍（旧数据的 stage/substage/icon 会被忽略）
json cleanProject(json p) {
    if (!p.contains("name")) p["name"] = "";
    if (!p.contains("importance") || !p["importance"].is_number_integer())
        p["importance"] = 2;  // 1=低 2=中 3=高
    if (!p.contains("desc")) p["desc"] = "";
    if (!p.contains("version")) p["version"] = "";
    if (!p.contains("creator")) p["creator"] = "";
    if (!p.contains("owner") || !p["owner"].is_string() || p["owner"].get<std::string>().empty())
        p["owner"] = p.value("creator", "");
    if (!p.contains("created_at")) p["created_at"] = "";
    if (!p.contains("updated_at")) p["updated_at"] = p.value("created_at", "");
    if (!p.contains("members") || !p["members"].is_array())
        p["members"] = json::array();
    return p;
}

}  // namespace

void ProjectHandler::registerRoutes(http::Router& router, Guard* guard) {
    // 自营项目：公开列表（数据源为项目管理项目，默认无数据）
    router.add("GET", "/api/v1/self-apps",
               [guard](const http::Request& r) { return list(r, guard); });

    // 项目管理：列表 1 级可见；创建/编辑/删除/成员管理 4 级及以上
    router.add("GET", "/api/v1/projects",
               [guard](const http::Request& r) { return pmList(r, guard); });
    router.add("POST", "/api/v1/projects",
               [guard](const http::Request& r) { return pmCreate(r, guard); });
    router.add("PUT", "/api/v1/projects/",
               [guard](const http::Request& r) { return pmUpdate(r, guard); });
    router.add("DELETE", "/api/v1/projects/",
               [guard](const http::Request& r) {
                   if (r.pathOnly.find("/members") != std::string::npos)
                       return pmRemoveMember(r, guard);
                   return pmRemove(r, guard);
               });
    router.add("POST", "/api/v1/projects/",
               [guard](const http::Request& r) {
                   if (r.pathOnly.find("/members") != std::string::npos)
                       return pmAddMember(r, guard);
                   return guardErr(404, 404, "unknown project action");
               });
}

// ---------- 自营项目（公开列表，数据源为项目管理项目，默认无数据） ----------
http::Response ProjectHandler::list(const http::Request& req, Guard* g) {
    (void)req;
    json arr = json::array();
    for (auto& p : loadProjects(*g->cfg())["projects"]) arr.push_back(selfAppOf(cleanProject(p)));
    json j;
    j["code"] = 0;
    j["message"] = "ok";
    j["data"] = arr;
    return http::Response::ok(j.dump());
}

// ---------- 项目管理 ----------
http::Response ProjectHandler::pmList(const http::Request& req, Guard* g) {
    Actor actor;
    if (!requireProjectLevel(req, g, actor, 1)) return guardErr(403, 403, "forbidden");
    json arr = json::array();
    for (auto& p : loadProjects(*g->cfg())["projects"]) arr.push_back(cleanProject(p));
    json j;
    j["code"] = 0;
    j["message"] = "ok";
    j["data"] = arr;
    return http::Response::ok(j.dump());
}

http::Response ProjectHandler::pmCreate(const http::Request& req, Guard* g) {
    Actor actor;
    if (!requireProjectLevel(req, g, actor, 4)) return guardErr(403, 403, "forbidden");
    json body;
    try { body = json::parse(req.body); }
    catch (...) { return guardErr(400, 400, "invalid json"); }
    std::string name = str::trim(body.value("name", ""));
    if (name.empty()) return guardErr(400, 400, "name required");
    int importance = body.value("importance", 2);
    if (importance < 1 || importance > 3) return guardErr(400, 400, "importance must be 1..3");
    std::string version = str::trim(body.value("version", ""));

    json root = loadProjects(*g->cfg());
    int64_t id = root.value("next_id", 1);
    root["next_id"] = id + 1;

    json p;
    p["id"] = id;
    p["name"] = name;
    p["importance"] = importance;
    p["desc"] = body.value("desc", "");
    p["version"] = version;
    p["creator"] = actor.account;
    p["owner"] = actor.account;
    p["created_at"] = time_util::nowUtc();
    p["updated_at"] = time_util::nowUtc();
    p["members"] = json::array();
    p["members"].push_back(actor.account);  // 创建人自动加入成员
    // 可选初始成员：仅接受字符串账号，且不重复添加创建者
    if (body.contains("members") && body["members"].is_array()) {
        for (auto& m : body["members"]) {
            if (!m.is_string()) continue;
            std::string acc = str::trim(m.get<std::string>());
            if (acc.empty() || acc == actor.account) continue;
            bool dup = false;
            for (auto& e : p["members"])
                if (e.is_string() && e.get<std::string>() == acc) { dup = true; break; }
            if (!dup) p["members"].push_back(acc);
        }
    }
    root["projects"].push_back(p);

    if (!saveProjects(*g->cfg(), root)) return guardErr(500, 500, "save failed");
    log::info("project created: #" + std::to_string(id) + " " + name + " by " + actor.account);
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = p;
    return http::Response::ok(j.dump());
}

http::Response ProjectHandler::pmUpdate(const http::Request& req, Guard* g) {
    Actor actor;
    if (!requireProjectLevel(req, g, actor, 4)) return guardErr(403, 403, "forbidden");
    std::string idStr = projectIdOf(req);
    if (idStr.empty()) return guardErr(400, 400, "project id required");
    int64_t id = 0; try { id = std::stoll(idStr); } catch (...) { return guardErr(400, 400, "bad id"); }
    json body;
    try { body = json::parse(req.body); }
    catch (...) { return guardErr(400, 400, "invalid json"); }
    int importance = body.value("importance", -1);
    if (importance != -1 && (importance < 1 || importance > 3))
        return guardErr(400, 400, "importance must be 1..3");

    json root = loadProjects(*g->cfg());
    bool found = false;
    for (auto& p : root["projects"]) {
        if (p.value("id", (int64_t)-1) == id) {
            p["name"] = str::trim(body.value("name", p.value("name", "")));
            p["desc"] = body.value("desc", p.value("desc", ""));
            p["version"] = str::trim(body.value("version", p.value("version", "")));
            if (importance >= 1) p["importance"] = importance;
            p["updated_at"] = time_util::nowUtc();
            found = true;
            break;
        }
    }
    if (!found) return guardErr(404, 404, "project not found");
    if (!saveProjects(*g->cfg(), root)) return guardErr(500, 500, "save failed");
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

http::Response ProjectHandler::pmRemove(const http::Request& req, Guard* g) {
    Actor actor;
    if (!requireProjectLevel(req, g, actor, 4)) return guardErr(403, 403, "forbidden");
    std::string idStr = projectIdOf(req);
    if (idStr.empty()) return guardErr(400, 400, "project id required");
    int64_t id = 0; try { id = std::stoll(idStr); } catch (...) { return guardErr(400, 400, "bad id"); }

    json root = loadProjects(*g->cfg());
    json arr = json::array();
    bool found = false;
    for (auto& p : root["projects"]) {
        if (p.value("id", (int64_t)-1) == id) { found = true; continue; }
        arr.push_back(p);
    }
    if (!found) return guardErr(404, 404, "project not found");
    root["projects"] = arr;
    if (!saveProjects(*g->cfg(), root)) return guardErr(500, 500, "save failed");
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

http::Response ProjectHandler::pmAddMember(const http::Request& req, Guard* g) {
    Actor actor;
    if (!requireProjectLevel(req, g, actor, 4)) return guardErr(403, 403, "forbidden");
    std::string idStr = projectIdOf(req);
    if (idStr.empty()) return guardErr(400, 400, "project id required");
    int64_t id = 0; try { id = std::stoll(idStr); } catch (...) { return guardErr(400, 400, "bad id"); }
    json body;
    try { body = json::parse(req.body); }
    catch (...) { return guardErr(400, 400, "invalid json"); }
    std::string account = str::trim(body.value("account", ""));
    if (account.empty()) return guardErr(400, 400, "account required");

    json root = loadProjects(*g->cfg());
    for (auto& p : root["projects"]) {
        if (p.value("id", (int64_t)-1) != id) continue;
        for (auto& m : p["members"])
            if (m.is_string() && m.get<std::string>() == account)
                return guardErr(409, 409, "member exists");
        p["members"].push_back(account);
        if (!saveProjects(*g->cfg(), root)) return guardErr(500, 500, "save failed");
        json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
        return http::Response::ok(j.dump());
    }
    return guardErr(404, 404, "project not found");
}

http::Response ProjectHandler::pmRemoveMember(const http::Request& req, Guard* g) {
    Actor actor;
    if (!requireProjectLevel(req, g, actor, 4)) return guardErr(403, 403, "forbidden");
    std::string idStr = projectIdOf(req);
    if (idStr.empty()) return guardErr(400, 400, "project id required");
    int64_t id = 0; try { id = std::stoll(idStr); } catch (...) { return guardErr(400, 400, "bad id"); }
    json body;
    try { body = json::parse(req.body); }
    catch (...) { return guardErr(400, 400, "invalid json"); }
    std::string account = str::trim(body.value("account", ""));
    if (account.empty()) return guardErr(400, 400, "account required");

    json root = loadProjects(*g->cfg());
    for (auto& p : root["projects"]) {
        if (p.value("id", (int64_t)-1) != id) continue;
        json arr = json::array();
        for (auto& m : p["members"])
            if (!(m.is_string() && m.get<std::string>() == account))
                arr.push_back(m);
        p["members"] = arr;
        if (!saveProjects(*g->cfg(), root)) return guardErr(500, 500, "save failed");
        json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
        return http::Response::ok(j.dump());
    }
    return guardErr(404, 404, "project not found");
}

}  // namespace evwang