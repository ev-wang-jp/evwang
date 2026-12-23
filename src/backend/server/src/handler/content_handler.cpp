#include "handler/content_handler.h"

#include <errno.h>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

#include "db/db_util.h"
#include "util/log.h"
#include "util/string.h"

using json = nlohmann::json;

namespace evwang {

namespace fs = std::filesystem;

namespace {

std::string showcaseRoot(const Config& cfg) {
    return cfg.data_root + "/res/showcases";
}

// 从请求路径中提取 /api/v1/site/manage/showcases/{id} / .../third-services/{id} 的 id
int64_t pathId(const std::string& pathOnly, const std::string& pre) {
    size_t pos = pathOnly.find(pre);
    if (pos != 0) return 0;
    std::string rest = pathOnly.substr(pre.size());
    if (rest.empty()) return 0;
    auto slash = rest.find('/');
    std::string idStr = rest.substr(0, slash);  // 无斜杠时 substr(0,npos) 取整段
    try { return std::stoll(idStr); } catch (...) { return 0; }
}

std::string esc(db::Conn* c, const std::string& s) {
    return db::escape(c->raw(), s);
}

std::string imageContentType(const std::string& name) {
    std::string lower = name;
    for (auto& c : lower) c = (char)std::tolower((unsigned char)c);
    if (lower.find(".png") != std::string::npos) return "image/png";
    if (lower.find(".jpg") != std::string::npos || lower.find(".jpeg") != std::string::npos) return "image/jpeg";
    if (lower.find(".gif") != std::string::npos) return "image/gif";
    if (lower.find(".webp") != std::string::npos) return "image/webp";
    return "image/*";
}

json parseImages(const std::string& s) {
    if (s.empty()) return json::array();
    try {
        json j = json::parse(s);
        return j.is_array() ? j : json::array();
    } catch (...) {
        return json::array();
    }
}

int64_t toI64(const std::string& s) {
    if (s.empty()) return 0;
    try { return std::stoll(s); } catch (...) { return 0; }
}

json showcaseJson(const db::Row& r) {
    return json{{"id", r.values.size() > 0 ? toI64(r.values[0]) : 0},
                {"title", r.values.size() > 1 ? r.values[1] : ""},
                {"intro", r.values.size() > 2 ? r.values[2] : ""},
                {"detail", r.values.size() > 3 ? r.values[3] : ""},
                {"sort", r.values.size() > 4 ? toI64(r.values[4]) : 0},
                {"enabled", r.values.size() > 5 ? (r.values[5] == "1" ? 1 : 0) : 1},
                {"image_name", r.values.size() > 6 ? r.values[6] : ""},
                {"images", r.values.size() > 7 ? parseImages(r.values[7]) : json::array()},
                {"attach_name", r.values.size() > 8 ? r.values[8] : ""},
                {"attach_size", r.values.size() > 9 ? toI64(r.values[9]) : 0},
                {"created_at", r.values.size() > 10 ? r.values[10] : ""}};
}

json thirdJson(const db::Row& r) {
    return json{{"id", r.values.size() > 0 ? toI64(r.values[0]) : 0},
                {"name", r.values.size() > 1 ? r.values[1] : ""},
                {"description", r.values.size() > 2 ? r.values[2] : ""},
                {"sort", r.values.size() > 3 ? toI64(r.values[3]) : 0},
                {"enabled", r.values.size() > 4 ? (r.values[4] == "1" ? 1 : 0) : 1},
                {"external_url", r.values.size() > 5 ? r.values[5] : ""}};
}

bool requireManager(const http::Request& req, Guard* g, Actor& actor) {
    if (!g->resolve(req, actor)) { return false; }
    if (!g->internalOnly(actor)) { return false; }
    if (!g->isSuperAdmin(actor) && !g->requireLevel(actor, 4)) { return false; }
    return true;
}

}  // namespace

void ContentHandler::registerRoutes(http::Router& router, Guard* guard) {
    // 公开读取
    router.add("GET", "/api/v1/site/showcases", [guard](const http::Request& r) { return listShowcases(r, guard); });
    router.add("GET", "/api/v1/site/showcases/", [guard](const http::Request& r) { return showcaseFile(r, guard); });
    router.add("GET", "/api/v1/site/third-services", [guard](const http::Request& r) { return listThirdServices(r, guard); });
    router.add("GET", "/api/v1/site/contact", [guard](const http::Request& r) { return contactInfo(r, guard); });

    // 内部管理
    router.add("GET", "/api/v1/site/manage/showcases", [guard](const http::Request& r) { return manageList(r, guard); });
    router.add("GET", "/api/v1/site/manage/third-services", [guard](const http::Request& r) { return manageThirds(r, guard); });
    router.add("POST", "/api/v1/site/showcases", [guard](const http::Request& r) { return createShowcase(r, guard); });
    router.add("PUT", "/api/v1/site/manage/showcases/", [guard](const http::Request& r) { return updateShowcase(r, guard); });
    router.add("DELETE", "/api/v1/site/manage/showcases/", [guard](const http::Request& r) { return deleteShowcase(r, guard); });
    router.add("POST", "/api/v1/site/manage/showcases/image", [guard](const http::Request& r) { return uploadImage(r, guard); });
    router.add("POST", "/api/v1/site/third-services", [guard](const http::Request& r) { return createThird(r, guard); });
    router.add("PUT", "/api/v1/site/manage/third-services/", [guard](const http::Request& r) { return updateThird(r, guard); });
    router.add("DELETE", "/api/v1/site/manage/third-services/", [guard](const http::Request& r) { return deleteThird(r, guard); });
}

http::Response ContentHandler::contactInfo(const http::Request& req, Guard* g) {
    (void)req;
    std::string qq = "995411620";
    std::vector<db::Row> rows;
    if (g->conn()->query("SELECT v FROM site_config WHERE k='qq_group'", rows) && !rows.empty() &&
        !rows[0].values.empty()) {
        qq = rows[0].values[0];
    }
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = json{{"qq_group", qq}};
    return http::Response::ok(j.dump());
}

http::Response ContentHandler::listShowcases(const http::Request& req, Guard* g) {
    (void)req;
    std::vector<db::Row> rows;
    std::string sql =
        "SELECT id,title,intro,detail,sort,enabled,image_name,images,attach_name,attach_size,created_at "
        "FROM showcase_items WHERE enabled=1 ORDER BY sort ASC, id DESC";
    if (!g->conn()->query(sql, rows)) return guardErr(500, 500, "db error");
    json arr = json::array();
    for (auto& r : rows) arr.push_back(showcaseJson(r));
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = arr;
    return http::Response::ok(j.dump());
}

http::Response ContentHandler::showcaseFile(const http::Request& req, Guard* g) {
    // /api/v1/site/showcases/{id}/image 或 /{id}/image/{n} 或 /{id}/download（公开）
    std::string p = req.pathOnly;
    size_t base = std::string("/api/v1/site/showcases/").size();
    std::string rest = p.substr(base);
    size_t slash = rest.find('/');
    std::string idStr = rest.substr(0, slash);
    int64_t id = 0;
    try { id = std::stoll(idStr); } catch (...) { return guardErr(400, 400, "bad id"); }
    std::string tail = (slash == std::string::npos) ? "" : rest.substr(slash + 1);

    if (tail == "image" || tail.rfind("image/", 0) == 0) {
        // 图片：无下标取封面，有下标取图片集第 n 张
        int index = -1;
        if (tail.size() > 6) {
            try { index = std::stoi(tail.substr(6)); } catch (...) { return guardErr(400, 400, "bad index"); }
        }
        std::vector<db::Row> rows;
        if (!g->conn()->query("SELECT image_key,image_name,images FROM showcase_items WHERE id=" + std::to_string(id), rows))
            return guardErr(500, 500, "db error");
        if (rows.empty()) return guardErr(404, 404, "not found");
        std::string key, name;
        if (index < 0) {
            key = rows[0].values[0];
            name = rows[0].values[1];
        } else {
            json imgs = parseImages(rows[0].values.size() > 2 ? rows[0].values[2] : "");
            if (index < (int)imgs.size()) {
                key = imgs[index].value("key", "");
                name = imgs[index].value("name", "");
            }
        }
        if (key.empty()) return guardErr(404, 404, "no image");
        fs::path src = fs::path(showcaseRoot(*g->cfg())) / key;
        std::ifstream in(src, std::ios::binary);
        if (!in) return guardErr(404, 404, "image missing");
        std::stringstream ss; ss << in.rdbuf();
        http::Response resp;
        resp.status = 200;
        resp.content_type = imageContentType(name);
        resp.body = ss.str();
        std::string fn = name.empty() ? "image" : name;
        resp.setHeader("Content-Disposition", "inline; filename=\"" + fn + "\"");
        return resp;
    }

    // 附件下载
    if (tail != "download") return guardErr(404, 404, "not found");
    std::vector<db::Row> rows;
    if (!g->conn()->query("SELECT attach_key,attach_name FROM showcase_items WHERE id=" + std::to_string(id), rows))
        return guardErr(500, 500, "db error");
    if (rows.empty()) return guardErr(404, 404, "not found");
    std::string key = rows[0].values[0];
    std::string name = rows[0].values[1];
    if (key.empty()) return guardErr(404, 404, "no file");
    fs::path src = fs::path(showcaseRoot(*g->cfg())) / key;
    std::ifstream in(src, std::ios::binary);
    if (!in) return guardErr(404, 404, "file missing");
    std::stringstream ss; ss << in.rdbuf();
    http::Response resp;
    resp.status = 200; resp.content_type = "application/octet-stream"; resp.body = ss.str();
    resp.setHeader("Content-Disposition", "attachment; filename=\"" + (name.empty() ? "download" : name) + "\"");
    return resp;
}

http::Response ContentHandler::listThirdServices(const http::Request& req, Guard* g) {
    (void)req;
    std::vector<db::Row> rows;
    std::string sql =
        "SELECT id,name,description,sort,enabled,external_url "
        "FROM third_services WHERE enabled=1 ORDER BY sort ASC, id DESC";
    if (!g->conn()->query(sql, rows)) return guardErr(500, 500, "db error");
    json arr = json::array();
    for (auto& r : rows) arr.push_back(thirdJson(r));
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = arr;
    return http::Response::ok(j.dump());
}

http::Response ContentHandler::manageList(const http::Request& req, Guard* g) {
    Actor actor;
    if (!requireManager(req, g, actor)) return guardErr(403, 403, "需经理及以上等级");
    std::vector<db::Row> rows;
    if (!g->conn()->query(
            "SELECT id,title,intro,detail,sort,enabled,image_name,images,attach_name,attach_size,created_at "
            "FROM showcase_items ORDER BY sort ASC, id DESC", rows))
        return guardErr(500, 500, "db error");
    json arr = json::array();
    for (auto& r : rows) arr.push_back(showcaseJson(r));
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = arr;
    return http::Response::ok(j.dump());
}

http::Response ContentHandler::manageThirds(const http::Request& req, Guard* g) {
    Actor actor;
    if (!requireManager(req, g, actor)) return guardErr(403, 403, "需经理及以上等级");
    std::vector<db::Row> rows;
    if (!g->conn()->query(
            "SELECT id,name,description,sort,enabled,external_url "
            "FROM third_services ORDER BY sort ASC, id DESC", rows))
        return guardErr(500, 500, "db error");
    json arr = json::array();
    for (auto& r : rows) arr.push_back(thirdJson(r));
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = arr;
    return http::Response::ok(j.dump());
}

http::Response ContentHandler::createShowcase(const http::Request& req, Guard* g) {
    Actor actor;
    if (!requireManager(req, g, actor)) return guardErr(403, 403, "需经理及以上等级");
    std::string title = str::trim(req.queryValue("title"));
    std::string intro = str::trim(req.queryValue("intro"));
    std::string detail = req.queryValue("detail");
    std::string sortS = req.queryValue("sort");
    std::string enabledS = req.queryValue("enabled");
    std::string filename = str::trim(req.queryValue("filename"));
    if (title.empty()) return guardErr(400, 400, "title required");
    int sort = 0; try { sort = std::stoi(sortS); } catch (...) {}
    int enabled = (enabledS == "1") ? 1 : 0;

    std::string attachKey, attachName, attachSize;
    if (!req.body.empty()) {
        if (filename.empty()) filename = title;
        fs::path root = showcaseRoot(*g->cfg());
        std::error_code ec;
        fs::create_directories(root, ec);
        attachKey = std::to_string(actor.uid) + "_" + std::to_string(::rand()) + "_" + filename;
        fs::path dest = root / (attachKey + ".bin");
        {
            std::ofstream out(dest, std::ios::binary);
            out.write(req.body.data(), (std::streamsize)req.body.size());
            if (!out) return guardErr(500, 500, "file write failed");
        }
        attachKey = attachKey + ".bin";
        attachName = filename;
        attachSize = std::to_string(req.body.size());
    } else {
        attachKey = ""; attachName = ""; attachSize = "0";
    }

    std::string sql =
        "INSERT INTO showcase_items (title,intro,detail,sort,enabled,attach_key,attach_name,attach_size) "
        "VALUES ('" + esc(g->conn(), title) + "','" + esc(g->conn(), intro) + "','" +
        esc(g->conn(), detail) + "'," + std::to_string(sort) + "," + std::to_string(enabled) + ",'" +
        esc(g->conn(), attachKey) + "','" + esc(g->conn(), attachName) + "'," + attachSize + ")";
    if (g->conn()->exec(sql) < 0) return guardErr(500, 500, "db error");
    log::info("showcase created: " + title);
    json j; j["code"] = 0; j["message"] = "ok";
    j["data"] = json{{"id", toI64(g->conn()->lastInsertId())}};
    return http::Response::ok(j.dump());
}

http::Response ContentHandler::updateShowcase(const http::Request& req, Guard* g) {
    Actor actor;
    if (!requireManager(req, g, actor)) return guardErr(403, 403, "需经理及以上等级");
    int64_t id = pathId(req.pathOnly, "/api/v1/site/manage/showcases/");
    if (!id) return guardErr(400, 400, "bad id");
    std::vector<db::Row> rows;
    if (!g->conn()->query("SELECT id FROM showcase_items WHERE id=" + std::to_string(id), rows) || rows.empty())
        return guardErr(404, 404, "not found");

    std::string title = str::trim(req.queryValue("title"));
    std::string intro = str::trim(req.queryValue("intro"));
    std::string detail = req.queryValue("detail");
    std::string sortS = req.queryValue("sort");
    std::string enabledS = req.queryValue("enabled");
    std::string titleSql = title.empty() ? "title=title" : "title='" + esc(g->conn(), title) + "'";
    int sort = 0; if (!sortS.empty()) { try { sort = std::stoi(sortS); } catch (...) {} }
    int enabled = (enabledS == "0") ? 0 : 1;

    std::string sql =
        "UPDATE showcase_items SET " + titleSql + ", intro='" + esc(g->conn(), intro) + "', detail='" +
        esc(g->conn(), detail) + "', sort=" + std::to_string(sort) + ", enabled=" + std::to_string(enabled) +
        " WHERE id=" + std::to_string(id);
    if (g->conn()->exec(sql) < 0) return guardErr(500, 500, "db error");
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

http::Response ContentHandler::uploadImage(const http::Request& req, Guard* g) {
    Actor actor;
    if (!requireManager(req, g, actor)) return guardErr(403, 403, "需经理及以上等级");
    std::string idS = req.queryValue("id");
    int64_t id = 0;
    try { id = std::stoll(idS); } catch (...) { return guardErr(400, 400, "bad id"); }
    std::vector<db::Row> rows;
    if (!g->conn()->query("SELECT image_key,image_name,images FROM showcase_items WHERE id=" + std::to_string(id), rows) || rows.empty())
        return guardErr(404, 404, "not found");
    if (req.body.empty()) return guardErr(400, 400, "image content required");
    std::string filename = str::trim(req.queryValue("filename"));
    if (filename.empty()) filename = "image.png";

    fs::path root = showcaseRoot(*g->cfg());
    std::error_code ec;
    fs::create_directories(root, ec);
    std::string imageKey = std::to_string(actor.uid) + "_" + std::to_string(::rand()) + "_" + filename;
    fs::path dest = root / (imageKey + ".bin");
    {
        std::ofstream out(dest, std::ios::binary);
        out.write(req.body.data(), (std::streamsize)req.body.size());
        if (!out) return guardErr(500, 500, "file write failed");
    }
    imageKey = imageKey + ".bin";

    json imgs = parseImages(rows[0].values.size() > 2 ? rows[0].values[2] : "");
    imgs.push_back(json{{"key", imageKey}, {"name", filename}});
    std::string coverKey = rows[0].values[0];
    std::string coverName = rows[0].values[1];
    if (coverKey.empty()) { coverKey = imageKey; coverName = filename; }

    std::string sql =
        "UPDATE showcase_items SET image_key='" + esc(g->conn(), coverKey) + "', image_name='" +
        esc(g->conn(), coverName) + "', images='" + esc(g->conn(), imgs.dump()) +
        "' WHERE id=" + std::to_string(id);
    if (g->conn()->exec(sql) < 0) return guardErr(500, 500, "db error");
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = imgs;
    return http::Response::ok(j.dump());
}

http::Response ContentHandler::deleteShowcase(const http::Request& req, Guard* g) {
    // 多图删除：/api/v1/site/manage/showcases/{id}/images/{idx}
    if (req.pathOnly.find("/images/") != std::string::npos) return deleteImage(req, g);
    Actor actor;
    if (!requireManager(req, g, actor)) return guardErr(403, 403, "需经理及以上等级");
    int64_t id = pathId(req.pathOnly, "/api/v1/site/manage/showcases/");
    if (!id) return guardErr(400, 400, "bad id");
    std::vector<db::Row> rows;
    if (!g->conn()->query("SELECT image_key,attach_key,images FROM showcase_items WHERE id=" + std::to_string(id), rows))
        return guardErr(500, 500, "db error");
    if (rows.empty()) return guardErr(404, 404, "not found");
    std::error_code ec;
    fs::path root = showcaseRoot(*g->cfg());
    if (!rows[0].values.empty() && !rows[0].values[0].empty())
        fs::remove(root / rows[0].values[0], ec);
    if (rows[0].values.size() > 1 && !rows[0].values[1].empty())
        fs::remove(root / rows[0].values[1], ec);
    if (rows[0].values.size() > 2) {
        json imgs = parseImages(rows[0].values[2]);
        for (auto& im : imgs) {
            std::string k = im.value("key", "");
            if (!k.empty()) fs::remove(root / k, ec);
        }
    }
    if (g->conn()->exec("DELETE FROM showcase_items WHERE id=" + std::to_string(id)) < 0)
        return guardErr(500, 500, "db error");
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

http::Response ContentHandler::deleteImage(const http::Request& req, Guard* g) {
    Actor actor;
    if (!requireManager(req, g, actor)) return guardErr(403, 403, "需经理及以上等级");
    // /api/v1/site/manage/showcases/{id}/images/{idx}
    size_t base = std::string("/api/v1/site/manage/showcases/").size();
    std::string rest = req.pathOnly.substr(base);
    size_t slash = rest.find('/');
    if (slash == std::string::npos) return guardErr(400, 400, "bad id");
    int64_t id = 0;
    try { id = std::stoll(rest.substr(0, slash)); } catch (...) { return guardErr(400, 400, "bad id"); }
    std::string tail = rest.substr(slash + 1);
    if (tail.rfind("images/", 0) != 0) return guardErr(400, 400, "bad path");
    int idx = -1;
    try { idx = std::stoi(tail.substr(7)); } catch (...) { return guardErr(400, 400, "bad index"); }
    if (idx < 0) return guardErr(400, 400, "bad index");

    std::vector<db::Row> rows;
    if (!g->conn()->query("SELECT image_key,image_name,images FROM showcase_items WHERE id=" + std::to_string(id), rows))
        return guardErr(500, 500, "db error");
    if (rows.empty()) return guardErr(404, 404, "not found");
    json imgs = parseImages(rows[0].values.size() > 2 ? rows[0].values[2] : "");
    std::error_code ec;
    fs::path root = showcaseRoot(*g->cfg());
    if (imgs.empty()) {
        // 兼容旧数据：仅有封面、无 images 数组时，删除封面即清空
        if (idx != 0) return guardErr(404, 404, "image not found");
        if (!rows[0].values.empty() && !rows[0].values[0].empty())
            fs::remove(root / rows[0].values[0], ec);
        std::string sql =
            "UPDATE showcase_items SET image_key='', image_name='', images='' WHERE id=" + std::to_string(id);
        if (g->conn()->exec(sql) < 0) return guardErr(500, 500, "db error");
        json j; j["code"] = 0; j["message"] = "ok"; j["data"] = json::array();
        return http::Response::ok(j.dump());
    }
    if (idx >= (int)imgs.size()) return guardErr(404, 404, "image not found");

    std::string removedKey = imgs[idx].value("key", "");
    imgs.erase(imgs.begin() + idx);
    if (!removedKey.empty()) fs::remove(root / removedKey, ec);

    // 若删除的是封面，则将封面回退到第一张
    if (rows[0].values[0] == removedKey) {
        if (!imgs.empty()) {
            rows[0].values[0] = imgs[0].value("key", "");
            rows[0].values[1] = imgs[0].value("name", "");
        } else {
            rows[0].values[0] = "";
            rows[0].values[1] = "";
        }
    }

    std::string sql =
        "UPDATE showcase_items SET image_key='" + esc(g->conn(), rows[0].values[0]) + "', image_name='" +
        esc(g->conn(), rows[0].values[1]) + "', images='" + esc(g->conn(), imgs.dump()) +
        "' WHERE id=" + std::to_string(id);
    if (g->conn()->exec(sql) < 0) return guardErr(500, 500, "db error");
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = imgs;
    return http::Response::ok(j.dump());
}

http::Response ContentHandler::createThird(const http::Request& req, Guard* g) {
    Actor actor;
    if (!requireManager(req, g, actor)) return guardErr(403, 403, "需经理及以上等级");
    (void)actor;
    std::string name = str::trim(req.queryValue("name"));
    std::string description = str::trim(req.queryValue("description"));
    std::string external_url = str::trim(req.queryValue("external_url"));
    std::string sortS = req.queryValue("sort");
    std::string enabledS = req.queryValue("enabled");
    if (name.empty()) return guardErr(400, 400, "name required");
    int sort = 0; try { sort = std::stoi(sortS); } catch (...) {}
    int enabled = (enabledS == "1") ? 1 : 0;
    std::string sql =
        "INSERT INTO third_services (name,description,sort,enabled,external_url) VALUES ('" +
        esc(g->conn(), name) + "','" + esc(g->conn(), description) + "'," + std::to_string(sort) + "," +
        std::to_string(enabled) + ",'" + esc(g->conn(), external_url) + "')";
    if (g->conn()->exec(sql) < 0) return guardErr(500, 500, "db error");
    log::info("third service created: " + name);
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

http::Response ContentHandler::updateThird(const http::Request& req, Guard* g) {
    Actor actor;
    if (!requireManager(req, g, actor)) return guardErr(403, 403, "需经理及以上等级");
    int64_t id = pathId(req.pathOnly, "/api/v1/site/manage/third-services/");
    if (!id) return guardErr(400, 400, "bad id");
    std::vector<db::Row> rows;
    if (!g->conn()->query("SELECT id FROM third_services WHERE id=" + std::to_string(id), rows) || rows.empty())
        return guardErr(404, 404, "not found");
    std::string name = str::trim(req.queryValue("name"));
    std::string description = str::trim(req.queryValue("description"));
    std::string external_url = str::trim(req.queryValue("external_url"));
    std::string sortS = req.queryValue("sort");
    std::string enabledS = req.queryValue("enabled");
    std::string nameSql = name.empty() ? "name=name" : "name='" + esc(g->conn(), name) + "'";
    int sort = 0; if (!sortS.empty()) { try { sort = std::stoi(sortS); } catch (...) {} }
    int enabled = (enabledS == "0") ? 0 : 1;
    std::string sql =
        "UPDATE third_services SET " + nameSql + ", description='" + esc(g->conn(), description) +
        "', external_url='" + esc(g->conn(), external_url) + "', sort=" + std::to_string(sort) +
        ", enabled=" + std::to_string(enabled) + " WHERE id=" + std::to_string(id);
    if (g->conn()->exec(sql) < 0) return guardErr(500, 500, "db error");
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

http::Response ContentHandler::deleteThird(const http::Request& req, Guard* g) {
    Actor actor;
    if (!requireManager(req, g, actor)) return guardErr(403, 403, "需经理及以上等级");
    int64_t id = pathId(req.pathOnly, "/api/v1/site/manage/third-services/");
    if (!id) return guardErr(400, 400, "bad id");
    if (g->conn()->exec("DELETE FROM third_services WHERE id=" + std::to_string(id)) < 0)
        return guardErr(500, 500, "db error");
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

}  // namespace evwang