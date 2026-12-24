#include "meal_handler.h"

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <regex>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "auth/jwt.h"
#include "db/engine.h"
#include "http/router.h"
#include "http/static_file.h"
#include "util/log.h"

namespace fs = std::filesystem;

using json = nlohmann::json;

namespace evwang {

namespace {

std::mutex g_dbMutex;
auth::Jwt* g_jwt = nullptr;
std::string g_resRoot;
std::string g_cookbookPath;

const std::vector<std::string> kCategories = {
    "川菜", "粤菜", "湘菜", "鲁菜", "东北菜", "家常菜", "西餐", "小吃"};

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
    std::time_t t = std::time(nullptr);
    return std::to_string((long long)t);
}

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

int64_t ensureUser(const auth::JwtClaims& claims) {
    auto& eng = db::Engine::instance();
    int64_t uid = 0;
    try { uid = std::stoll(claims.uid); } catch (...) { uid = 0; }
    if (uid <= 0) return 0;

    std::vector<std::vector<std::string>> rows;
    eng.query("SELECT id FROM users WHERE id=" + std::to_string(uid) + " LIMIT 1", rows);
    if (!rows.empty()) return uid;

    std::string account = claims.account.empty() ? ("user_" + std::to_string(uid)) : claims.account;
    eng.exec("INSERT INTO users(id, account, display_name, points, status, created_at) VALUES("
             + std::to_string(uid) + ",'" + sqlEscape(account) + "','" + sqlEscape(account)
             + "',0,'enabled','" + nowStr() + "')");
    eng.persist("users");
    return uid;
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

    if (!eng.hasTable("meal_dishes")) {
        std::vector<db::ColumnDef> cols;
        cols.push_back(mkcol("id", "", false, true));
        cols.push_back(mkcol("name", "", false, false));
        cols.push_back(mkcol("category", "", false, false));
        cols.push_back(mkcol("image", "", true, false));
        cols.push_back(mkcol("clicks", "0", true, false));
        cols.push_back(mkcol("ingredients", "", true, false));
        cols.push_back(mkcol("seasonings", "", true, false));
        cols.push_back(mkcol("method", "", true, false));
        cols.push_back(mkcol("uploader", "", true, false));
        cols.push_back(mkcol("uploader_id", "0", true, false));
        cols.push_back(mkcol("created_at", "", true, false));
        cols.push_back(mkcol("status", "approved", true, false));
        cols.push_back(mkcol("approver_id", "0", true, false));
        eng.createTable("meal_dishes", cols, {});
        eng.persist("meal_dishes");
    } else {
        eng.addColumn("meal_dishes", mkcol("image", "", true, false));
        eng.addColumn("meal_dishes", mkcol("seasonings", "", true, false));
    }

    if (!eng.hasTable("meal_ingredients")) {
        std::vector<db::ColumnDef> cols;
        cols.push_back(mkcol("id", "", false, true));
        cols.push_back(mkcol("name", "", false, false));
        cols.push_back(mkcol("image", "", true, false));
        eng.createTable("meal_ingredients", cols, {});
        eng.persist("meal_ingredients");
    }

    if (!eng.hasTable("meal_seasonings")) {
        std::vector<db::ColumnDef> cols;
        cols.push_back(mkcol("id", "", false, true));
        cols.push_back(mkcol("name", "", false, false));
        cols.push_back(mkcol("image", "", true, false));
        eng.createTable("meal_seasonings", cols, {});
        eng.persist("meal_seasonings");
    }

    eng.addColumn("meal_dishes", mkcol("status", "approved", true, false));
    eng.addColumn("meal_dishes", mkcol("approver_id", "0", true, false));
}

void insertDish(const std::string& name, const std::string& category,
                const std::string& image,
                const std::string& ingredients, const std::string& seasonings,
                const std::string& method,
                const std::string& uploader, int64_t uploaderId,
                const std::string& status) {
    auto& eng = db::Engine::instance();
    eng.exec("INSERT INTO meal_dishes(name,category,image,clicks,ingredients,seasonings,method,uploader,uploader_id,created_at,status) VALUES('"
             + sqlEscape(name) + "','" + sqlEscape(category) + "','" + sqlEscape(image)
             + "',0,'" + sqlEscape(ingredients) + "','" + sqlEscape(seasonings)
             + "','" + sqlEscape(method) + "','" + sqlEscape(uploader) + "',"
             + std::to_string(uploaderId) + ",'" + nowStr() + "','" + sqlEscape(status) + "')");
}

json dishJson(const std::vector<std::string>& r) {
    json d;
    d["id"] = r.size() > 0 ? std::stoll(r[0]) : 0;
    d["name"] = r.size() > 1 ? r[1] : "";
    d["category"] = r.size() > 2 ? r[2] : "";
    d["image"] = r.size() > 3 ? r[3] : "";
    d["clicks"] = r.size() > 4 ? std::stoll(r[4]) : 0;
    d["ingredients"] = r.size() > 5 ? r[5] : "";
    d["seasonings"] = r.size() > 6 ? r[6] : "";
    d["method"] = r.size() > 7 ? r[7] : "";
    d["uploader"] = r.size() > 8 ? r[8] : "";
    d["uploader_id"] = r.size() > 9 ? std::stoll(r[9]) : 0;
    d["created_at"] = r.size() > 10 ? r[10] : "";
    d["status"] = r.size() > 11 ? r[11] : "approved";
    d["approver_id"] = r.size() > 12 ? std::stoll(r[12]) : 0;
    return d;
}

int64_t parseDishId(const std::string& path) {
    const std::string prefix = "/api/v1/meal/dishes/";
    if (path.size() <= prefix.size() || path.compare(0, prefix.size(), prefix) != 0)
        return 0;
    size_t start = prefix.size();
    size_t end = path.find('/', start);
    if (end == std::string::npos) end = path.size();
    std::string idStr = path.substr(start, end - start);
    if (idStr.empty()) return 0;
    for (char c : idStr) if (c < '0' || c > '9') return 0;
    try { return std::stoll(idStr); } catch (...) { return 0; }
}

std::string stripExt(const std::string& filename) {
    size_t pos = filename.rfind('.');
    if (pos == std::string::npos) return filename;
    return filename.substr(0, pos);
}

bool scanAndUpsertDict(const std::string& dir, const std::string& table, const std::string& colName) {
    auto& eng = db::Engine::instance();
    fs::path p(dir);
    if (!fs::exists(p) || !fs::is_directory(p)) {
        log::info("meal: dict dir not found, skip: " + dir);
        return false;
    }

    std::vector<std::string> existing;
    {
        std::vector<std::vector<std::string>> rows;
        eng.query("SELECT " + colName + " FROM " + table, rows);
        existing.reserve(rows.size());
        for (auto& r : rows) if (!r.empty()) existing.push_back(r[0]);
    }

    size_t added = 0;
    for (const auto& entry : fs::directory_iterator(p)) {
        if (!entry.is_regular_file()) continue;
        std::string fname = entry.path().filename().string();
        std::string base = stripExt(fname);
        if (base.empty()) continue;

        bool exists = std::find(existing.begin(), existing.end(), base) != existing.end();
        if (exists) continue;

        eng.exec("INSERT INTO " + table + "(" + colName + ",image) VALUES('"
                 + sqlEscape(base) + "','" + sqlEscape(fname) + "')");
        existing.push_back(base);
        added++;
    }

    if (added) {
        eng.persist(table);
        log::info("meal: seeded " + std::to_string(added) + " rows into " + table);
    }
    return true;
}

std::string mapCategory(const std::string& dishName) {
    if (dishName.find("鸡") != std::string::npos || dishName.find("牛") != std::string::npos
        || dishName.find("鱼") != std::string::npos || dishName.find("猪肉") != std::string::npos
        || dishName.find("肉") != std::string::npos) {
        if (dishName.find("麻辣") != std::string::npos || dishName.find("水煮") != std::string::npos
            || dishName.find("麻婆") != std::string::npos) return "川菜";
        if (dishName.find("清蒸") != std::string::npos) return "粤菜";
    }
    if (dishName.find("饭") != std::string::npos || dishName.find("面") != std::string::npos) return "家常菜";
    if (dishName.find("饺") != std::string::npos || dishName.find("包") != std::string::npos
        || dishName.find("春卷") != std::string::npos || dishName.find("粥") != std::string::npos) return "小吃";
    if (dishName.find("沙拉") != std::string::npos || dishName.find("披萨") != std::string::npos
        || dishName.find("汉堡") != std::string::npos || dishName.find("热狗") != std::string::npos
        || dishName.find("蛋糕") != std::string::npos || dishName.find("薯条") != std::string::npos) return "西餐";
    return "家常菜";
}

void parseCookbook(const std::string& mdPath) {
    auto& eng = db::Engine::instance();
    if (!fs::exists(mdPath)) {
        log::info("meal: cookbook.md not found at " + mdPath);
        return;
    }

    std::ifstream in(mdPath);
    if (!in) return;
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    std::vector<std::string> existingNames;
    {
        std::vector<std::vector<std::string>> rows;
        eng.query("SELECT name FROM meal_dishes", rows);
        existingNames.reserve(rows.size());
        for (auto& r : rows) if (!r.empty()) existingNames.push_back(r[0]);
    }

    std::regex reTitle(R"(##\s+\d+\.\s*(.+))");
    std::regex reIngredients(R"(\*{0,2}食材[：:]\*{0,2}\s*(.+))");
    std::regex reSeasonings(R"(\*{0,2}调料[：:]\*{0,2}\s*(.+))");
    std::regex reSeasonings2(R"(\*{0,2}腌料[：:]\*{0,2}\s*(.+))");
    std::regex reDip(R"(\*{0,2}蘸料[：:]\*{0,2}\s*(.+))");
    std::regex reMethod(R"(\*{0,2}做法[：:]\*{0,2}\s*)");

    std::vector<std::pair<std::string, std::string>> dishesImgs;
    fs::path dishesDir(g_resRoot + "/dishes");
    if (fs::exists(dishesDir)) {
        for (const auto& e : fs::directory_iterator(dishesDir)) {
            if (!e.is_regular_file()) continue;
            std::string b = stripExt(e.path().filename().string());
            dishesImgs.push_back({b, e.path().filename().string()});
        }
    }

    std::vector<std::string> lines;
    {
        std::string cur;
        for (char c : content) {
            if (c == '\n') {
                lines.push_back(cur);
                cur.clear();
            } else if (c != '\r') {
                cur += c;
            }
        }
        if (!cur.empty()) lines.push_back(cur);
    }

    size_t totalAdded = 0;
    for (size_t i = 0; i < lines.size(); ++i) {
        std::smatch m;
        if (!std::regex_search(lines[i], m, reTitle)) continue;

        std::string dishName = m[1].str();
        while (!dishName.empty() && (dishName.back() == ' ' || dishName.back() == '\t'))
            dishName.pop_back();
        while (!dishName.empty() && (dishName.front() == ' ' || dishName.front() == '\t'))
            dishName.erase(dishName.begin());

        bool exists = std::find(existingNames.begin(), existingNames.end(), dishName) != existingNames.end();
        if (exists) continue;

        std::string ingredients, seasonings, method;
        bool inMethod = false;
        std::vector<std::string> methodSteps;

        for (size_t j = i + 1; j < lines.size(); ++j) {
            if (std::regex_search(lines[j], m, reTitle)) break;
            if (std::regex_search(lines[j], m, reIngredients)) {
                ingredients = m[1].str();
                continue;
            }
            if (std::regex_search(lines[j], m, reSeasonings)
                || std::regex_search(lines[j], m, reSeasonings2)
                || std::regex_search(lines[j], m, reDip)) {
                if (!seasonings.empty()) seasonings += "\n";
                seasonings += m[1].str();
                continue;
            }
            if (std::regex_search(lines[j], m, reMethod)) {
                inMethod = true;
                continue;
            }
            if (inMethod) {
                std::string line = lines[j];
                size_t firstChar = line.find_first_not_of(" \t\r\n-*");
                if (firstChar == std::string::npos) continue;
                std::string trimmed = line.substr(firstChar);
                while (!trimmed.empty() && (trimmed.back() == ' ' || trimmed.back() == '\t'))
                    trimmed.pop_back();
                if (trimmed.empty()) continue;

                if (trimmed.front() >= '1' && trimmed.front() <= '9') {
                    size_t p = trimmed.find(". ");
                    if (p != std::string::npos) trimmed = trimmed.substr(p + 2);
                    p = trimmed.find("、");
                    if (p != std::string::npos) trimmed = trimmed.substr(p + 1);
                }
                methodSteps.push_back(trimmed);
            }
        }

        auto clean = [](std::string& s) {
            std::regex md(R"(\*{1,2}|_{1,2})");
            s = std::regex_replace(s, md, "");
            while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.erase(s.begin());
            while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
        };
        clean(ingredients);
        clean(seasonings);

        if (method.empty()) {
            for (size_t k = 0; k < methodSteps.size(); ++k) {
                if (k) method += "\n";
                method += methodSteps[k];
            }
        }

        std::string imageFile;
        for (auto& p : dishesImgs) {
            if (p.first == dishName || dishName.find(p.first) != std::string::npos
                || p.first.find(dishName) != std::string::npos) {
                imageFile = p.second;
                break;
            }
        }

        std::string category = mapCategory(dishName);

        insertDish(dishName, category, imageFile, ingredients, seasonings, method,
                   "system", 0, "approved");
        existingNames.push_back(dishName);
        totalAdded++;
    }

    if (totalAdded) {
        eng.persist("meal_dishes");
        log::info("meal: seeded " + std::to_string(totalAdded) + " dishes from cookbook.md");
    }
}

void appendDishToCookbook(const json& dish) {
    std::string path = g_cookbookPath;
    if (path.empty()) {
        log::error("meal: cookbook path not configured, cannot append");
        return;
    }

    int nextNum = 1;
    {
        std::ifstream in(path);
        if (in) {
            std::string line;
            while (std::getline(in, line)) {
                if (line.rfind("## ", 0) == 0) nextNum++;
            }
        }
    }

    std::ofstream out(path, std::ios::app);
    if (!out) {
        log::error("meal: append cookbook failed: " + path);
        return;
    }

    std::string name = dish.value("name", "");
    std::string ingredients = dish.value("ingredients", "");
    std::string seasonings = dish.value("seasonings", "");
    std::string method = dish.value("method", "");

    out << "\n## " << nextNum << ". " << name << "\n";
    if (!ingredients.empty())
        out << "*食材：*" << ingredients << "\n";
    if (!seasonings.empty())
        out << "*调料：*" << seasonings << "\n";
    out << "*做法：*\n";

    std::vector<std::string> steps;
    {
        std::string cur;
        for (char c : method) {
            if (c == '\n') { steps.push_back(cur); cur.clear(); }
            else cur += c;
        }
        if (!cur.empty()) steps.push_back(cur);
    }
    for (size_t i = 0; i < steps.size(); ++i) {
        out << (i + 1) << ". " << steps[i] << "\n";
    }
    out.flush();
    out.close();
    log::info("meal: dish appended to cookbook.md: " + name + " (#" + std::to_string(nextNum) + ")");
}

}  // namespace

void MealHandler::init(auth::Jwt* jwt, const std::string& resRoot, const std::string& cookbookPath) {
    g_jwt = jwt;
    g_resRoot = resRoot;
    g_cookbookPath = cookbookPath;
    std::lock_guard<std::mutex> lk(g_dbMutex);
    ensureSchema();
    loadDefaults(resRoot, cookbookPath);
}

void MealHandler::loadDefaults(const std::string& resRoot, const std::string& cookbookPath) {
    std::string ingDir = resRoot + "/ingredients";
    std::string seaDir = resRoot + "/seasonings";
    scanAndUpsertDict(ingDir, "meal_ingredients", "name");
    scanAndUpsertDict(seaDir, "meal_seasonings", "name");

    parseCookbook(cookbookPath);
}

http::Response serveMealStatic(const http::Request& req) {
    const std::string prefix = "/meal-static/";
    if (req.pathOnly.size() <= prefix.size() || req.pathOnly.compare(0, prefix.size(), prefix) != 0)
        return http::Response::notFound("not found");
    std::string rel = req.pathOnly.substr(prefix.size());
    if (rel.empty()) return http::Response::notFound("not found");
    if (rel.front() != '/') rel = "/" + rel;

    http::Response res;
    if (http::serveStaticFile(g_resRoot, rel, false, res)) return res;
    return http::Response::notFound("not found");
}

void MealHandler::registerRoutes(http::Router& router) {
    router.add("GET", "/meal-static/",
               [](const http::Request& req) { return serveMealStatic(req); });

    router.add("GET", "/api/v1/meal/ping",
               [](const http::Request& req) { return ping(req); });

    router.add("GET", "/api/v1/meal/ingredients",
               [](const http::Request& req) { return listIngredients(req); });
    router.add("GET", "/api/v1/meal/seasonings",
               [](const http::Request& req) { return listSeasonings(req); });

    router.add("GET", "/api/v1/meal/dishes",
               [](const http::Request& req) { return listDishes(req); });
    router.add("POST", "/api/v1/meal/dishes",
               [](const http::Request& req) { return addDish(req); });

    router.add("GET", "/api/v1/meal/dishes/pending",
               [](const http::Request& req) { return listPendingDishes(req); });
    router.add("POST", "/api/v1/meal/dishes/review",
               [](const http::Request& req) { return reviewDish(req); });

    router.add("GET", "/api/v1/meal/dishes/",
               [](const http::Request& req) { return getDish(req); });
    router.add("POST", "/api/v1/meal/dishes/",
               [](const http::Request& req) { return clickDish(req); });
}

http::Response MealHandler::ping(const http::Request&) {
    return okJson(std::string("pong"));
}

http::Response MealHandler::listIngredients(const http::Request&) {
    std::lock_guard<std::mutex> lk(g_dbMutex);
    auto& eng = db::Engine::instance();

    json data = json::array();
    std::vector<std::vector<std::string>> rows;
    eng.query("SELECT id,name,image FROM meal_ingredients ORDER BY name", rows);
    for (auto& r : rows) {
        json item;
        item["id"] = r.size() > 0 ? std::stoll(r[0]) : 0;
        item["name"] = r.size() > 1 ? r[1] : "";
        item["image"] = r.size() > 2 ? r[2] : "";
        data.push_back(item);
    }
    return okJson(data);
}

http::Response MealHandler::listSeasonings(const http::Request&) {
    std::lock_guard<std::mutex> lk(g_dbMutex);
    auto& eng = db::Engine::instance();

    json data = json::array();
    std::vector<std::vector<std::string>> rows;
    eng.query("SELECT id,name,image FROM meal_seasonings ORDER BY name", rows);
    for (auto& r : rows) {
        json item;
        item["id"] = r.size() > 0 ? std::stoll(r[0]) : 0;
        item["name"] = r.size() > 1 ? r[1] : "";
        item["image"] = r.size() > 2 ? r[2] : "";
        data.push_back(item);
    }
    return okJson(data);
}

http::Response MealHandler::listDishes(const http::Request& req) {
    auth::JwtClaims claims;
    if (!resolveActor(req, claims)) return errJson(401, 401, "unauthorized");

    std::lock_guard<std::mutex> lk(g_dbMutex);
    auto& eng = db::Engine::instance();

    json data;
    data["dishes"] = json::array();
    data["categories"] = kCategories;

    std::vector<std::vector<std::string>> rows;
    eng.query("SELECT id,name,category,image,clicks,ingredients,seasonings,method,"
              "uploader,uploader_id,created_at,status,approver_id "
              "FROM meal_dishes WHERE status='approved' ORDER BY id DESC", rows);
    for (auto& r : rows) data["dishes"].push_back(dishJson(r));
    return okJson(data);
}

http::Response MealHandler::getDish(const http::Request& req) {
    auth::JwtClaims claims;
    if (!resolveActor(req, claims)) return errJson(401, 401, "unauthorized");

    int64_t id = parseDishId(req.pathOnly);
    if (id <= 0) return errJson(400, 400, "bad id");

    std::lock_guard<std::mutex> lk(g_dbMutex);
    auto& eng = db::Engine::instance();

    std::vector<std::vector<std::string>> rows;
    eng.query("SELECT id,name,category,image,clicks,ingredients,seasonings,method,"
              "uploader,uploader_id,created_at,status,approver_id "
              "FROM meal_dishes WHERE id=" + std::to_string(id) + " LIMIT 1", rows);
    if (rows.empty()) return errJson(404, 404, "菜品不存在");

    json data;
    data["dish"] = dishJson(rows[0]);
    return okJson(data);
}

http::Response MealHandler::addDish(const http::Request& req) {
    auth::JwtClaims claims;
    if (!resolveActor(req, claims)) return errJson(401, 401, "unauthorized");

    json body;
    try { body = json::parse(req.body); } catch (...) { return errJson(400, 400, "invalid json"); }
    std::string name = body.value("name", "");
    std::string category = body.value("category", "");
    name.erase(0, name.find_first_not_of(" \t\r\n"));
    name.erase(name.find_last_not_of(" \t\r\n") + 1);
    category.erase(0, category.find_first_not_of(" \t\r\n"));
    category.erase(category.find_last_not_of(" \t\r\n") + 1);
    if (name.empty() || category.empty())
        return errJson(400, 400, "菜名和分类不能为空");

    if (std::find(kCategories.begin(), kCategories.end(), category) == kCategories.end())
        return errJson(400, 400, "不支持的分类");

    std::string ingredients = body.value("ingredients", "");
    std::string seasonings = body.value("seasonings", "");
    std::string method = body.value("method", "");
    ingredients.erase(0, ingredients.find_first_not_of(" \t\r\n"));
    ingredients.erase(ingredients.find_last_not_of(" \t\r\n") + 1);
    seasonings.erase(0, seasonings.find_first_not_of(" \t\r\n"));
    seasonings.erase(seasonings.find_last_not_of(" \t\r\n") + 1);
    method.erase(0, method.find_first_not_of(" \t\r\n"));
    method.erase(method.find_last_not_of(" \t\r\n") + 1);

    std::lock_guard<std::mutex> lk(g_dbMutex);
    int64_t uid = ensureUser(claims);
    std::string uploader = claims.account.empty() ? ("user_" + std::to_string(uid)) : claims.account;
    std::string status = (claims.main_level >= 4) ? "approved" : "pending";

    auto& eng = db::Engine::instance();
    insertDish(name, category, "", ingredients, seasonings, method, uploader, uid, status);
    eng.persist("meal_dishes");
    int64_t newId = eng.lastInsertId();

    std::vector<std::vector<std::string>> rows;
    eng.query("SELECT id,name,category,image,clicks,ingredients,seasonings,method,"
              "uploader,uploader_id,created_at,status,approver_id "
              "FROM meal_dishes WHERE id=" + std::to_string(newId) + " LIMIT 1", rows);
    if (rows.empty())
        return errJson(500, 500, "dish create failed");

    json dish = dishJson(rows[0]);
    if (status == "approved") {
        appendDishToCookbook(dish);
    }

    json data;
    data["dish"] = dish;
    return okJson(data);
}

http::Response MealHandler::listPendingDishes(const http::Request& req) {
    auth::JwtClaims claims;
    if (!resolveActor(req, claims)) return errJson(401, 401, "unauthorized");
    if (claims.main_level < 4) return errJson(403, 403, "无审核权限");

    std::lock_guard<std::mutex> lk(g_dbMutex);
    auto& eng = db::Engine::instance();

    json data;
    data["dishes"] = json::array();

    std::vector<std::vector<std::string>> rows;
    eng.query("SELECT id,name,category,image,clicks,ingredients,seasonings,method,"
              "uploader,uploader_id,created_at,status,approver_id "
              "FROM meal_dishes WHERE status='pending' ORDER BY id DESC", rows);
    for (auto& r : rows) data["dishes"].push_back(dishJson(r));
    return okJson(data);
}

http::Response MealHandler::reviewDish(const http::Request& req) {
    auth::JwtClaims claims;
    if (!resolveActor(req, claims)) return errJson(401, 401, "unauthorized");
    if (claims.main_level < 4) return errJson(403, 403, "无审核权限");

    json body;
    try { body = json::parse(req.body); } catch (...) { return errJson(400, 400, "invalid json"); }
    int64_t id = body.value("id", (int64_t)0);
    std::string action = body.value("action", "");
    if (id <= 0) return errJson(400, 400, "无效的菜品ID");
    if (action != "approve" && action != "reject") return errJson(400, 400, "无效的操作");

    std::lock_guard<std::mutex> lk(g_dbMutex);
    auto& eng = db::Engine::instance();

    std::vector<std::vector<std::string>> rows;
    eng.query("SELECT id FROM meal_dishes WHERE id=" + std::to_string(id) + " LIMIT 1", rows);
    if (rows.empty()) return errJson(404, 404, "菜品不存在");

    int64_t approver = 0;
    try { approver = std::stoll(claims.uid); } catch (...) { approver = 0; }
    std::string newStatus = (action == "approve") ? "approved" : "rejected";
    eng.exec("UPDATE meal_dishes SET status='" + newStatus + "', approver_id=" + std::to_string(approver)
             + " WHERE id=" + std::to_string(id));
    eng.persist("meal_dishes");

    if (action == "approve") {
        std::vector<std::vector<std::string>> full;
        eng.query("SELECT id,name,category,image,clicks,ingredients,seasonings,method,"
                  "uploader,uploader_id,created_at,status,approver_id "
                  "FROM meal_dishes WHERE id=" + std::to_string(id) + " LIMIT 1", full);
        if (!full.empty()) {
            json dish = dishJson(full[0]);
            appendDishToCookbook(dish);
        }
    }

    rows.clear();
    eng.query("SELECT id,name,category,image,clicks,ingredients,seasonings,method,"
              "uploader,uploader_id,created_at,status,approver_id "
              "FROM meal_dishes WHERE id=" + std::to_string(id) + " LIMIT 1", rows);
    json data;
    data["dish"] = rows.empty() ? json::object() : dishJson(rows[0]);
    return okJson(data);
}

http::Response MealHandler::clickDish(const http::Request& req) {
    auth::JwtClaims claims;
    if (!resolveActor(req, claims)) return errJson(401, 401, "unauthorized");

    int64_t id = parseDishId(req.pathOnly);
    if (id <= 0) return errJson(400, 400, "bad id");

    std::lock_guard<std::mutex> lk(g_dbMutex);
    auto& eng = db::Engine::instance();

    std::vector<std::vector<std::string>> rows;
    eng.query("SELECT id FROM meal_dishes WHERE id=" + std::to_string(id) + " LIMIT 1", rows);
    if (rows.empty()) return errJson(404, 404, "菜品不存在");

    eng.exec("UPDATE meal_dishes SET clicks=clicks+1 WHERE id=" + std::to_string(id));
    eng.persist("meal_dishes");

    rows.clear();
    eng.query("SELECT id,name,category,image,clicks,ingredients,seasonings,method,"
              "uploader,uploader_id,created_at,status,approver_id "
              "FROM meal_dishes WHERE id=" + std::to_string(id) + " LIMIT 1", rows);
    if (rows.empty()) return errJson(404, 404, "菜品不存在");

    json data;
    data["dish"] = dishJson(rows[0]);
    return okJson(data);
}

}  // namespace evwang