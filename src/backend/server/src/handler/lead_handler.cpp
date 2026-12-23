#include "handler/lead_handler.h"

#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
#include <chrono>
#include <algorithm>

#include <nlohmann/json.hpp>

#include "util/log.h"
#include "util/string.h"
#include "util/time.h"
#include "net/http_client.h"

using json = nlohmann::json;

namespace evwang {

namespace fs = std::filesystem;

namespace {

std::mutex& leadMutex() { static std::mutex m; return m; }

std::string leadTasksPath(const Config& cfg) { return cfg.data_root + "/res/leadgen_tasks.json"; }

json defaultStore() {
    return json{{"tasks", json::array()}, {"next_id", 1}};
}

json loadStore(const Config& cfg) {
    std::lock_guard<std::mutex> lk(leadMutex());
    std::ifstream in(leadTasksPath(cfg));
    if (!in) return defaultStore();
    try {
        json j;
        in >> j;
        if (!j.contains("tasks") || !j["tasks"].is_array()) return defaultStore();
        if (!j.contains("next_id") || !j["next_id"].is_number_integer()) j["next_id"] = 1;
        return j;
    } catch (...) {
        return defaultStore();
    }
}

bool saveStore(const Config& cfg, const json& j) {
    std::lock_guard<std::mutex> lk(leadMutex());
    std::error_code ec;
    fs::create_directories(fs::path(leadTasksPath(cfg)).parent_path(), ec);
    std::ofstream out(leadTasksPath(cfg), std::ios::trunc);
    if (!out) return false;
    out << j.dump(2);
    return true;
}

// 按 id 查找任务（调用方须已持锁或在主线程单次操作）
json* findTask(json& store, int64_t id) {
    for (auto& t : store["tasks"]) {
        if (t.value("id", (int64_t)-1) == id) return &t;
    }
    return nullptr;
}

// 从 /api/v1/leadgen/tasks/<id>[/xxx] 提取任务 id
std::string taskIdOf(const http::Request& req) {
    const std::string pre = "/api/v1/leadgen/tasks/";
    if (req.pathOnly.rfind(pre, 0) != 0) return "";
    std::string rest = req.pathOnly.substr(pre.size());
    auto slash = rest.find('/');
    return rest.substr(0, slash);
}

bool requireLeadLevel(const http::Request& req, Guard* g, Actor& actor, int minLevel) {
    if (!g->resolve(req, actor)) return false;
    if (!g->internalOnly(actor)) return false;
    if (!g->requireLevel(actor, minLevel)) return false;
    return true;
}

// -------------------- 平台适配器（当前为模拟实现，预留真实接入点） --------------------

struct VideoHit {
    std::string video_id;
    std::string title;
    std::string author;
    std::string url;
    std::string publish_time;
};

struct CommentHit {
    std::string user;
    std::string text;
    std::string comment_time;
};

// 关键词命中：评论文本包含任一意向词即收录
bool commentHits(const std::string& text, const json& hitKeywords) {
    if (!hitKeywords.is_array()) return false;
    for (auto& kw : hitKeywords) {
        if (!kw.is_string()) continue;
        std::string k = kw.get<std::string>();
        if (!k.empty() && text.find(k) != std::string::npos) return true;
    }
    return false;
}

std::string matchedKeyword(const std::string& text, const json& hitKeywords) {
    for (auto& kw : hitKeywords) {
        if (!kw.is_string()) continue;
        std::string k = kw.get<std::string>();
        if (!k.empty() && text.find(k) != std::string::npos) return k;
    }
    return "";
}

// 模拟：按关键词在指定平台搜索视频（真实接入时替换为各平台 API 调用）
std::vector<VideoHit> mockSearchVideos(const std::string& platform,
                                        const std::string& keyword,
                                        int maxAgeDays) {
    std::vector<VideoHit> out;
    const int n = 3;
    for (int i = 1; i <= n; ++i) {
        VideoHit v;
        v.video_id = platform + "_vid_" + std::to_string(i);
        v.title = keyword + " 相关视频 " + std::to_string(i) + " · " + platform;
        v.author = platform + "_博主_" + std::to_string(i * 7);
        v.url = "https://" + platform + ".com/video/" + v.video_id;
        v.publish_time = time_util::nowUtc();
        out.push_back(v);
    }
    return out;
}

// 模拟：拉取单帖评论（真实接入时替换为各平台评论 API）
std::vector<CommentHit> mockFetchComments(const std::string& platform,
                                          const std::string& videoId,
                                          int maxComments) {
    std::vector<CommentHit> out;
    static const char* samples[] = {
        "这个多少钱？想了解一下",
        "怎么联系老板？有实体店吗",
        "价格挺合适的，已私信",
        "效果怎么样，求真实反馈",
        "看起来不错，收藏了",
    };
    int limit = std::min(maxComments, (int)(sizeof(samples) / sizeof(samples[0])));
    for (int i = 0; i < limit; ++i) {
        CommentHit c;
        c.user = platform + "_用户_" + std::to_string(i + 100);
        c.text = samples[i];
        c.comment_time = time_util::nowUtc();
        out.push_back(c);
    }
    return out;
}

// 调用 Node.js 爬虫服务（Playwright 浏览器自动化）
// 服务地址：http://127.0.0.1:8010/api/crawl
// 请求体：{ platforms, keyword, video_age_days, comment_window_hours, max_comments_per_video, hit_keywords }
// 返回体：{ code, data: { scanned_videos, hit_comments, results: [...] } }
json callCrawlerService(const std::string& keyword, const json& platforms,
                        int videoAgeDays, int maxComments,
                        const json& hitKws) {
    json reqBody;
    reqBody["keyword"] = keyword;
    reqBody["platforms"] = platforms;
    reqBody["video_age_days"] = videoAgeDays;
    reqBody["max_comments_per_video"] = maxComments;
    reqBody["hit_keywords"] = hitKws;

    std::string body = reqBody.dump();
    std::vector<net::Header> headers;
    headers.emplace_back("Content-Type", "application/json");
    headers.emplace_back("Content-Length", std::to_string(body.size()));

    net::HttpResp resp = net::httpRequest("POST", "http://127.0.0.1:8010/api/crawl",
                                         headers, body, nullptr, 120000);
    if (!resp.ok) {
        log::warn("leadgen crawler service unreachable: " + resp.error);
        return json::object();
    }
    try {
        return json::parse(resp.body);
    } catch (...) {
        log::warn("leadgen crawler response parse failed");
        return json::object();
    }
}

// 后台线程：执行获客任务（调用爬虫服务 + 关键词过滤已在爬虫侧完成）
void runTaskAsync(const Config& cfg, int64_t taskId) {
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    json store = loadStore(cfg);
    json* task = findTask(store, taskId);
    if (!task) return;

    std::string keyword = task->value("keyword", "");
    json platforms = (*task)["platforms"];
    int maxAgeDays = (*task).value("video_age_days", 30);
    int maxComments = (*task).value("max_comments_per_video", 50);
    json hitKws = (*task)["hit_keywords"];

    (*task)["status"] = "running";
    saveStore(cfg, store);

    // 调用爬虫服务（Playwright 浏览器自动化，B 站真实抓取）
    json crawlerResp = callCrawlerService(keyword, platforms, maxAgeDays, maxComments, hitKws);

    int64_t scanned = 0;
    int64_t hits = 0;

    if (crawlerResp.value("code", -1) == 0 && crawlerResp.contains("data")) {
        const json& data = crawlerResp["data"];
        scanned = data.value("scanned_videos", 0);
        hits = data.value("hit_comments", 0);

        if (data.contains("results") && data["results"].is_array()) {
            for (const auto& r : data["results"]) {
                (*task)["results"].push_back(r);
            }
        }
    } else {
        // 爬虫服务不可用时，降级为 mock 数据，保证流程可演示
        log::warn("leadgen crawler failed, fallback to mock");
        if (platforms.is_array()) {
            for (auto& p : platforms) {
                if (!p.is_string()) continue;
                std::string platform = p.get<std::string>();
                auto videos = mockSearchVideos(platform, keyword, maxAgeDays);
                for (auto& v : videos) {
                    auto comments = mockFetchComments(platform, v.video_id, maxComments);
                    for (auto& c : comments) {
                        if (!commentHits(c.text, hitKws)) continue;
                        json r;
                        r["platform"] = platform;
                        r["video_id"] = v.video_id;
                        r["video_title"] = v.title;
                        r["video_url"] = v.url;
                        r["video_author"] = v.author;
                        r["video_publish_time"] = v.publish_time;
                        r["comment_user"] = c.user;
                        r["comment_user_uid"] = "";
                        r["comment_user_url"] = "";
                        r["comment_text"] = c.text;
                        r["comment_time"] = c.comment_time;
                        r["matched_keyword"] = matchedKeyword(c.text, hitKws);
                        (*task)["results"].push_back(r);
                        hits++;
                    }
                    scanned++;
                }
            }
        }
    }

    // 完成
    json s3 = loadStore(cfg);
    if (json* t3 = findTask(s3, taskId)) {
        (*t3)["status"] = "done";
        (*t3)["progress"]["scanned_videos"] = scanned;
        (*t3)["progress"]["hit_comments"] = hits;
        (*t3)["results"] = (*task)["results"];
        saveStore(cfg, s3);
    }
    log::info("leadgen task done: #" + std::to_string(taskId) +
              " scanned=" + std::to_string(scanned) +
              " hits=" + std::to_string(hits));
}

}  // namespace

void LeadHandler::registerRoutes(http::Router& router, Guard* guard) {
    router.add("POST", "/api/v1/leadgen/tasks",
               [guard](const http::Request& r) { return createTask(r, guard); });
    router.add("GET", "/api/v1/leadgen/tasks",
               [guard](const http::Request& r) { return listTasks(r, guard); });
    router.add("GET", "/api/v1/leadgen/tasks/",
               [guard](const http::Request& r) { return taskDetail(r, guard); });
    router.add("DELETE", "/api/v1/leadgen/tasks/",
               [guard](const http::Request& r) { return deleteTask(r, guard); });
}

http::Response LeadHandler::createTask(const http::Request& req, Guard* g) {
    Actor actor;
    if (!requireLeadLevel(req, g, actor, 1)) return guardErr(403, 403, "forbidden");

    json body;
    try { body = json::parse(req.body); }
    catch (...) { return guardErr(400, 400, "invalid json"); }

    std::string keyword = str::trim(body.value("keyword", ""));
    if (keyword.empty()) return guardErr(400, 400, "keyword required");

    json platforms = body.value("platforms", json::array({"douyin"}));
    if (!platforms.is_array() || platforms.empty())
        return guardErr(400, 400, "platforms required");

    int videoAgeDays = body.value("video_age_days", 30);
    int commentWindowHours = body.value("comment_window_hours", 72);
    int maxCommentsPerVideo = body.value("max_comments_per_video", 50);

    json hitKeywords = body.value("hit_keywords",
                                   json::array({"多少钱", "怎么联系", "价格"}));
    if (!hitKeywords.is_array() || hitKeywords.empty())
        hitKeywords = json::array({"多少钱", "怎么联系", "价格"});

    json store = loadStore(*g->cfg());
    int64_t id = store.value("next_id", 1);
    store["next_id"] = id + 1;

    json task;
    task["id"] = id;
    task["keyword"] = keyword;
    task["platforms"] = platforms;
    task["video_age_days"] = videoAgeDays;
    task["comment_window_hours"] = commentWindowHours;
    task["max_comments_per_video"] = maxCommentsPerVideo;
    task["hit_keywords"] = hitKeywords;
    task["status"] = "pending";
    task["created_by"] = actor.account;
    task["created_at"] = time_util::nowUtc();
    task["progress"] = json{{"scanned_videos", 0}, {"hit_comments", 0}};
    task["results"] = json::array();

    store["tasks"].push_back(task);
    if (!saveStore(*g->cfg(), store)) return guardErr(500, 500, "save failed");

    // 启动后台线程执行任务
    std::thread(runTaskAsync, *g->cfg(), id).detach();

    log::info("leadgen task created: #" + std::to_string(id) +
              " keyword=" + keyword + " by " + actor.account);

    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = task;
    return http::Response::ok(j.dump());
}

http::Response LeadHandler::listTasks(const http::Request& req, Guard* g) {
    Actor actor;
    if (!requireLeadLevel(req, g, actor, 1)) return guardErr(403, 403, "forbidden");

    json store = loadStore(*g->cfg());
    json arr = json::array();
    // 倒序：最新的在前
    for (auto it = store["tasks"].rbegin(); it != store["tasks"].rend(); ++it) {
        json t = *it;
        // 列表不返回完整 results，只返回计数
        if (t.contains("results") && t["results"].is_array()) {
            t["result_count"] = t["results"].size();
            t.erase("results");
        }
        arr.push_back(t);
    }
    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = arr;
    return http::Response::ok(j.dump());
}

http::Response LeadHandler::taskDetail(const http::Request& req, Guard* g) {
    Actor actor;
    if (!requireLeadLevel(req, g, actor, 1)) return guardErr(403, 403, "forbidden");

    std::string idStr = taskIdOf(req);
    if (idStr.empty()) return guardErr(400, 400, "task id required");
    int64_t id = 0;
    try { id = std::stoll(idStr); } catch (...) { return guardErr(400, 400, "bad id"); }

    json store = loadStore(*g->cfg());
    json* task = findTask(store, id);
    if (!task) return guardErr(404, 404, "task not found");

    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = *task;
    return http::Response::ok(j.dump());
}

http::Response LeadHandler::deleteTask(const http::Request& req, Guard* g) {
    Actor actor;
    if (!requireLeadLevel(req, g, actor, 4)) return guardErr(403, 403, "forbidden");

    std::string idStr = taskIdOf(req);
    if (idStr.empty()) return guardErr(400, 400, "task id required");
    int64_t id = 0;
    try { id = std::stoll(idStr); } catch (...) { return guardErr(400, 400, "bad id"); }

    json store = loadStore(*g->cfg());
    json arr = json::array();
    bool found = false;
    for (auto& t : store["tasks"]) {
        if (t.value("id", (int64_t)-1) == id) { found = true; continue; }
        arr.push_back(t);
    }
    if (!found) return guardErr(404, 404, "task not found");
    store["tasks"] = arr;
    if (!saveStore(*g->cfg(), store)) return guardErr(500, 500, "save failed");

    json j; j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

}  // namespace evwang