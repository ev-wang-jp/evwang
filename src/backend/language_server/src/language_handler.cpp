#include "language_handler.h"

#include <algorithm>
#include <ctime>
#include <mutex>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "auth/jwt.h"
#include "db/engine.h"
#include "http/router.h"
#include "util/log.h"

using json = nlohmann::json;

namespace evwang {

namespace {

// 自研引擎非线程安全，language_server 多线程 HTTP 必须串行化所有 DB 访问
std::mutex g_dbMutex;
auth::Jwt* g_jwt = nullptr;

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

// 解析 Bearer token → claims；鉴权关闭（g_jwt 为空）时放行并返回空 claims
bool resolveActor(const http::Request& req, auth::JwtClaims& out) {
    if (!g_jwt) {
        out.uid = "0";
        out.account = "guest";
        return true;
    }
    std::string auth;
    if (!req.header("authorization", auth)) return false;
    const std::string prefix = "Bearer ";
    if (auth.size() <= prefix.size() || auth.compare(0, prefix.size(), prefix) != 0)
        return false;
    return g_jwt->verify(auth.substr(prefix.size()), out);
}

// 确保当前用户在 users 表中存在（首次访问即入表，points 默认 0），返回 uid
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

void seedBuiltinSets();
void insertWord(int64_t setId, const std::string& word, const std::string& kana,
                const std::string& meaning, const std::string& category,
                const std::string& example, int seq);

void ensureSchema() {
    auto& eng = db::Engine::instance();

    // users 表由引擎 bootstrapSchema 自建（与主服务表结构一致，含 points 默认 0），
    // 是全用户积分排名的基准：未参与用户 points 为 0 也会入榜；首次访问语言接口按
    // JWT 自动入表，主服务也可经 /internal/sync-users 推送全量用户。

    if (!eng.hasTable("lang_sets")) {
        std::vector<db::ColumnDef> cols;
        auto mkcol = [](const std::string& n, const std::string& d, bool hd, bool ai) {
            db::ColumnDef c; c.name = n; c.default_ = d; c.has_default = hd;
            c.auto_incr = ai; c.not_null = true; return c;
        };
        cols.push_back(mkcol("id", "", false, true));
        cols.push_back(mkcol("language", "", false, false));
        cols.push_back(mkcol("level", "", false, false));
        cols.push_back(mkcol("read_label", "", true, false));
        cols.push_back(mkcol("created_at", "", true, false));
        eng.createTable("lang_sets", cols, {{"language", "level"}});
        eng.persist("lang_sets");
    }
    if (!eng.hasTable("lang_words")) {
        std::vector<db::ColumnDef> cols;
        auto mkcol = [](const std::string& n, const std::string& d, bool hd, bool ai) {
            db::ColumnDef c; c.name = n; c.default_ = d; c.has_default = hd;
            c.auto_incr = ai; c.not_null = true; return c;
        };
        cols.push_back(mkcol("id", "", false, true));
        cols.push_back(mkcol("set_id", "", false, false));
        cols.push_back(mkcol("word", "", false, false));
        cols.push_back(mkcol("kana", "", true, false));
        cols.push_back(mkcol("meaning", "", true, false));
        cols.push_back(mkcol("category", "", true, false));
        cols.push_back(mkcol("example", "", true, false));
        cols.push_back(mkcol("seq", "0", true, false));
        eng.createTable("lang_words", cols, {});
        eng.persist("lang_words");
    }
    if (!eng.hasTable("lang_progress")) {
        std::vector<db::ColumnDef> cols;
        auto mkcol = [](const std::string& n, const std::string& d, bool hd, bool ai) {
            db::ColumnDef c; c.name = n; c.default_ = d; c.has_default = hd;
            c.auto_incr = ai; c.not_null = true; return c;
        };
        cols.push_back(mkcol("user_id", "", false, false));
        cols.push_back(mkcol("set_id", "", false, false));
        cols.push_back(mkcol("word", "", false, false));
        cols.push_back(mkcol("learned", "0", true, false));
        cols.push_back(mkcol("updated_at", "", true, false));
        eng.createTable("lang_progress", cols, {{"user_id", "set_id", "word"}});
        eng.persist("lang_progress");
    }
    if (!eng.hasTable("lang_quiz")) {
        std::vector<db::ColumnDef> cols;
        auto mkcol = [](const std::string& n, const std::string& d, bool hd, bool ai) {
            db::ColumnDef c; c.name = n; c.default_ = d; c.has_default = hd;
            c.auto_incr = ai; c.not_null = true; return c;
        };
        cols.push_back(mkcol("id", "", false, true));
        cols.push_back(mkcol("user_id", "", false, false));
        cols.push_back(mkcol("set_id", "0", true, false));
        cols.push_back(mkcol("correct", "0", true, false));
        cols.push_back(mkcol("total", "0", true, false));
        cols.push_back(mkcol("created_at", "", true, false));
        eng.createTable("lang_quiz", cols, {});
        eng.persist("lang_quiz");
    }

    // 首次：内置词库种子入库（与原主服务硬编码种子一致）
    std::vector<std::vector<std::string>> rows;
    eng.query("SELECT COUNT(*) FROM lang_sets", rows);
    long long cnt = 0;
    if (!rows.empty() && !rows[0].empty()) {
        try { cnt = std::stoll(rows[0][0]); } catch (...) {}
    }
    if (cnt == 0) seedBuiltinSets();
}

// 种子词库（英语基础 / 日语 N5），字段与客户端解析约定一致
void insertWord(int64_t setId, const std::string& word, const std::string& kana,
                const std::string& meaning, const std::string& category,
                const std::string& example, int seq) {
    auto& eng = db::Engine::instance();
    std::string sql = "INSERT INTO lang_words(set_id,word,kana,meaning,category,example,seq) VALUES("
                      + std::to_string(setId) + ",'" + sqlEscape(word) + "','"
                      + sqlEscape(kana) + "','" + sqlEscape(meaning) + "','"
                      + sqlEscape(category) + "','" + sqlEscape(example) + "',"
                      + std::to_string(seq) + ")";
    eng.exec(sql);
}

void seedBuiltinSets() {
    auto& eng = db::Engine::instance();

    eng.exec("INSERT INTO lang_sets(language,level,read_label,created_at) VALUES('英语','基础','音标','"
             + nowStr() + "')");
    int64_t enId = eng.lastInsertId();
    struct W { const char* word; const char* kana; const char* meaning; const char* cat; const char* ex; };
    W en[] = {
        {"hello","həˈloʊ","你好；喂","greeting","Hello, world!"},
        {"world","wɜːrld","世界","greeting","The world is big."},
        {"thank","θæŋk","感谢","greeting","Thank you very much."},
        {"good","ɡʊd","好的","common","It is a good idea."},
        {"morning","ˈmɔːrnɪŋ","早晨","common","Good morning."},
        {"book","bʊk","书","noun","This is my book."},
        {"water","ˈwɔːtər","水","noun","I drink water."},
        {"time","taɪm","时间","noun","What time is it?"},
        {"friend","frend","朋友","person","He is my friend."},
        {"study","ˈstʌdi","学习","verb","I study English."},
        {"eat","iːt","吃","verb","I eat rice."},
        {"happy","ˈhæpi","快乐的","adj","I am happy."},
        {"sun","sʌn","太阳","noun","The sun is bright."},
        {"music","ˈmjuːzɪk","音乐","noun","I like music."},
        {"family","ˈfæməli","家庭","person","I love my family."},
    };
    for (int i = 0; i < (int)(sizeof(en)/sizeof(en[0])); ++i)
        insertWord(enId, en[i].word, en[i].kana, en[i].meaning, en[i].cat, en[i].ex, i);

    eng.exec("INSERT INTO lang_sets(language,level,read_label,created_at) VALUES('日语','N5','假名','"
             + nowStr() + "')");
    int64_t jaId = eng.lastInsertId();
    W ja[] = {
        {"おはよう","おはよう","早上好","greeting","おはようございます。"},
        {"ありがとう","ありがとう","谢谢","greeting","ありがとうございます。"},
        {"こんにちは","こんにちは","你好（白天）","greeting","こんにちは。"},
        {"さようなら","さようなら","再见","greeting","さようなら。"},
        {"水","みず","水","noun","水を飲みます。"},
        {"本","ほん","书","noun","本を読みます。"},
        {"友だち","ともだち","朋友","person","友だちがいます。"},
        {"食べる","たべる","吃","verb","ご飯を食べる。"},
        {"行く","いく","去","verb","学校へ行く。"},
        {"大きい","おおきい","大的","adj","大きい犬。"},
    };
    for (int i = 0; i < (int)(sizeof(ja)/sizeof(ja[0])); ++i)
        insertWord(jaId, ja[i].word, ja[i].kana, ja[i].meaning, ja[i].cat, ja[i].ex, i);

    eng.persist("lang_sets");
    eng.persist("lang_words");
}

int64_t findSetId(const std::string& language, const std::string& level) {
    std::vector<std::vector<std::string>> rows;
    db::Engine::instance().query(
        "SELECT id FROM lang_sets WHERE language='" + sqlEscape(language)
        + "' AND level='" + sqlEscape(level) + "' LIMIT 1", rows);
    if (rows.empty() || rows[0].empty()) return 0;
    try { return std::stoll(rows[0][0]); } catch (...) { return 0; }
}

int64_t userPoints(int64_t uid) {
    std::vector<std::vector<std::string>> rows;
    db::Engine::instance().query(
        "SELECT points FROM users WHERE id=" + std::to_string(uid) + " LIMIT 1", rows);
    if (rows.empty() || rows[0].empty()) return 0;
    try { return std::stoll(rows[0][0]); } catch (...) { return 0; }
}

void addPoints(int64_t uid, int64_t delta) {
    if (delta == 0 || uid <= 0) return;
    db::Engine::instance().exec(
        "UPDATE users SET points=points+" + std::to_string(delta) + " WHERE id=" + std::to_string(uid));
    db::Engine::instance().persist("users");
}

}  // namespace

void LanguageHandler::init(auth::Jwt* jwt) {
    g_jwt = jwt;
    std::lock_guard<std::mutex> lk(g_dbMutex);
    ensureSchema();
}

void LanguageHandler::registerRoutes(http::Router& router) {
    router.add("GET", "/api/v1/language/ping",
               [](const http::Request& req) { return ping(req); });
    router.add("GET", "/api/v1/language/sets",
               [](const http::Request& req) { return listSets(req); });
    router.add("POST", "/api/v1/language/progress",
               [](const http::Request& req) { return reportProgress(req); });
    router.add("POST", "/api/v1/language/quiz",
               [](const http::Request& req) { return submitQuiz(req); });
    router.add("GET", "/api/v1/language/ranking",
               [](const http::Request& req) { return ranking(req); });
    router.add("GET", "/api/v1/language/me",
               [](const http::Request& req) { return me(req); });
    router.add("POST", "/api/v1/language/internal/sync-users",
               [](const http::Request& req) { return syncUsers(req); });
}

http::Response LanguageHandler::ping(const http::Request&) {
    return okJson(std::string("pong"));
}

http::Response LanguageHandler::listSets(const http::Request& req) {
    auth::JwtClaims claims;
    if (!resolveActor(req, claims)) return errJson(401, 401, "unauthorized");

    std::lock_guard<std::mutex> lk(g_dbMutex);
    auto& eng = db::Engine::instance();

    json data;
    data["sets"] = json::array();

    std::vector<std::vector<std::string>> sets;
    eng.query("SELECT id, language, level, read_label FROM lang_sets ORDER BY id", sets);
    for (auto& sr : sets) {
        if (sr.size() < 4) continue;
        json s;
        s["language"] = sr[1];
        s["level"] = sr[2];
        s["read_label"] = sr[3].empty() ? "读音" : sr[3];
        s["words"] = json::array();
        std::vector<std::vector<std::string>> words;
        eng.query("SELECT word,kana,meaning,category,example,seq FROM lang_words WHERE set_id="
                  + sr[0] + " ORDER BY seq, id", words);
        for (auto& wr : words) {
            if (wr.size() < 6) continue;
            json w;
            w["word"] = wr[0];
            w["kana"] = wr[1];
            w["meaning"] = wr[2];
            w["category"] = wr[3];
            w["example"] = wr[4];
            s["words"].push_back(w);
        }
        data["sets"].push_back(s);
    }
    return okJson(data);
}

http::Response LanguageHandler::reportProgress(const http::Request& req) {
    auth::JwtClaims claims;
    if (!resolveActor(req, claims)) return errJson(401, 401, "unauthorized");

    json body;
    try { body = json::parse(req.body); } catch (...) { return errJson(400, 400, "invalid json"); }
    std::string language = body.value("language", "");
    std::string level = body.value("level", "");
    std::string word = body.value("word", "");
    bool learned = body.value("learned", false);
    if (language.empty() || level.empty() || word.empty())
        return errJson(400, 400, "language/level/word required");

    std::lock_guard<std::mutex> lk(g_dbMutex);
    int64_t uid = ensureUser(claims);
    int64_t setId = findSetId(language, level);
    if (setId <= 0) return errJson(404, 404, "vocab set not found");

    auto& eng = db::Engine::instance();
    // 查旧状态：仅当从「未学 → 已学」时才加分（幂等，避免重复加分）
    std::vector<std::vector<std::string>> rows;
    eng.query("SELECT learned FROM lang_progress WHERE user_id=" + std::to_string(uid)
              + " AND set_id=" + std::to_string(setId) + " AND word='" + sqlEscape(word)
              + "' LIMIT 1", rows);
    bool wasLearned = false;
    if (!rows.empty() && !rows[0].empty()) {
        try { wasLearned = std::stoll(rows[0][0]) != 0; } catch (...) {}
    }

    std::string ts = nowStr();
    if (rows.empty()) {
        eng.exec("INSERT INTO lang_progress(user_id,set_id,word,learned,updated_at) VALUES("
                 + std::to_string(uid) + "," + std::to_string(setId) + ",'" + sqlEscape(word)
                 + "'," + (learned ? "1" : "0") + ",'" + ts + "')");
    } else {
        eng.exec("UPDATE lang_progress SET learned=" + std::string(learned ? "1" : "0")
                 + ", updated_at='" + ts + "' WHERE user_id=" + std::to_string(uid)
                 + " AND set_id=" + std::to_string(setId) + " AND word='" + sqlEscape(word) + "'");
    }
    eng.persist("lang_progress");

    if (learned && !wasLearned) addPoints(uid, 1);

    json data;
    data["learned"] = learned;
    data["points"] = userPoints(uid);
    return okJson(data);
}

http::Response LanguageHandler::submitQuiz(const http::Request& req) {
    auth::JwtClaims claims;
    if (!resolveActor(req, claims)) return errJson(401, 401, "unauthorized");

    json body;
    try { body = json::parse(req.body); } catch (...) { return errJson(400, 400, "invalid json"); }
    int correct = body.value("correct", 0);
    int total = body.value("total", 0);
    std::string language = body.value("language", "");
    std::string level = body.value("level", "");
    if (correct < 0) correct = 0;

    std::lock_guard<std::mutex> lk(g_dbMutex);
    int64_t uid = ensureUser(claims);
    int64_t setId = findSetId(language, level);

    db::Engine::instance().exec(
        "INSERT INTO lang_quiz(user_id,set_id,correct,total,created_at) VALUES("
        + std::to_string(uid) + "," + std::to_string(setId) + "," + std::to_string(correct)
        + "," + std::to_string(total) + ",'" + nowStr() + "')");
    db::Engine::instance().persist("lang_quiz");

    // 每答对一题 +1 分（答错不扣分）
    if (correct > 0) addPoints(uid, correct);

    json data;
    data["correct"] = correct;
    data["total"] = total;
    data["points"] = userPoints(uid);
    return okJson(data);
}

http::Response LanguageHandler::ranking(const http::Request& req) {
    auth::JwtClaims claims;
    if (!resolveActor(req, claims)) return errJson(401, 401, "unauthorized");

    std::lock_guard<std::mutex> lk(g_dbMutex);
    auto& eng = db::Engine::instance();

    std::vector<std::vector<std::string>> rows;
    // 全用户排名：按积分降序，未参与用户 points 默认 0 也会出现在榜中
    eng.query("SELECT id, account, display_name, points FROM users ORDER BY points DESC, id ASC", rows);

    json data;
    data["rows"] = json::array();
    int rank = 0;
    for (auto& r : rows) {
        if (r.size() < 4) continue;
        ++rank;
        json row;
        row["rank"] = rank;
        row["uid"] = r[0];
        row["account"] = r[1];
        row["display_name"] = r[2].empty() ? r[1] : r[2];
        try { row["points"] = std::stoll(r[3]); } catch (...) { row["points"] = 0; }
        data["rows"].push_back(row);
    }
    data["total"] = (int)rows.size();
    return okJson(data);
}

http::Response LanguageHandler::me(const http::Request& req) {
    auth::JwtClaims claims;
    if (!resolveActor(req, claims)) return errJson(401, 401, "unauthorized");

    std::lock_guard<std::mutex> lk(g_dbMutex);
    int64_t uid = ensureUser(claims);

    json data;
    data["uid"] = uid;
    data["points"] = userPoints(uid);

    std::vector<std::vector<std::string>> rows;
    db::Engine::instance().query(
        "SELECT set_id, COUNT(*) FROM lang_progress WHERE user_id=" + std::to_string(uid)
        + " AND learned=1 GROUP BY set_id", rows);
    json learned = json::object();
    for (auto& r : rows) {
        if (r.size() < 2) continue;
        try { learned[r[0]] = std::stoll(r[1]); } catch (...) {}
    }
    data["learned_per_set"] = learned;
    return okJson(data);
}

http::Response LanguageHandler::syncUsers(const http::Request& req) {
    // 主服务把全量用户推过来，未参与用户 points 默认 0；已存在用户不覆盖 points
    json body;
    try { body = json::parse(req.body); } catch (...) { return errJson(400, 400, "invalid json"); }
    if (!body.is_array()) return errJson(400, 400, "array expected");

    std::lock_guard<std::mutex> lk(g_dbMutex);
    auto& eng = db::Engine::instance();
    int n = 0;
    for (auto& u : body) {
        if (!u.is_object()) continue;
        std::string idStr = u.value("id", "");
        std::string account = u.value("account", "");
        std::string displayName = u.value("display_name", account);
        if (idStr.empty() || account.empty()) continue;
        int64_t uid = 0;
        try { uid = std::stoll(idStr); } catch (...) { continue; }
        if (uid <= 0) continue;

        std::vector<std::vector<std::string>> rows;
        eng.query("SELECT id FROM users WHERE id=" + std::to_string(uid) + " LIMIT 1", rows);
        if (rows.empty()) {
            eng.exec("INSERT INTO users(id, account, display_name, points, status, created_at) VALUES("
                     + std::to_string(uid) + ",'" + sqlEscape(account) + "','"
                     + sqlEscape(displayName) + "',0,'enabled','" + nowStr() + "')");
        } else {
            eng.exec("UPDATE users SET display_name='" + sqlEscape(displayName)
                     + "', account='" + sqlEscape(account) + "' WHERE id=" + std::to_string(uid));
        }
        ++n;
    }
    eng.persist("users");

    json data;
    data["synced"] = n;
    return okJson(data);
}

}  // namespace evwang