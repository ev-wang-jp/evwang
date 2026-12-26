#include "handler/video_handler.h"
#include "net/http_client.h"
#include "util/guard.h"
#include "util/log.h"
#include "db/db_util.h"
#include "db/engine.h"
#include "auth/jwt.h"
#include <nlohmann/json.hpp>
#include <string>
#include <vector>
#include <sstream>
#include <ctime>

using json = nlohmann::json;

namespace evwang {

namespace {

http::Response errJson(int status, int code, const std::string& msg) {
    json j;
    j["code"] = code;
    j["message"] = msg;
    j["data"] = nullptr;
    return http::Response::json(status, j.dump());
}

http::Response forwardToVideo(const http::Request& req, Guard* g) {
    const std::string& target = g->cfg()->http.video_target;
    if (target.empty()) {
        log::warn("video service not configured (video_target empty)");
        return errJson(502, 502, "视频服务暂不可用，请稍后重试");
    }

    std::vector<net::Header> headers;
    for (auto& kv : req.headers) {
        if (kv.first == "host") continue;
        if (kv.first == "content-length") continue;
        headers.emplace_back(kv.first, kv.second);
    }
    if (!req.body.empty())
        headers.emplace_back("Content-Length", std::to_string(req.body.size()));

    net::HttpResp up = net::httpRequest(req.method, target + req.path, headers,
                                        req.body, nullptr, 30000);
    if (!up.ok) {
        log::warn("video service unreachable: " + up.error);
        return errJson(502, 502, "视频服务暂不可用，请稍后重试");
    }

    http::Response r;
    r.status = (int)up.status;
    auto it = up.headers.find("content-type");
    r.content_type = it != up.headers.end() ? it->second
                                            : "application/json; charset=utf-8";
    r.body = up.body;
    return r;
}

}  // namespace

void VideoHandler::registerRoutes(http::Router& router, Guard* guard) {
    // 视频列表 → 直接转发
    router.add("GET", "/api/v1/videos", [guard](const http::Request& req) {
        return forwardToVideo(req, guard);
    });

    // 播放扣费 → 主服务扣费后再转发
    router.add("POST", "/api/v1/videos/play", [guard](const http::Request& req) {
        Actor actor;
        if (!guard->resolve(req, actor)) return errJson(401, 401, "unauthorized");

        auto body = json::parse(req.body, nullptr, false);
        if (body.is_discarded()) return errJson(400, 400, "invalid body");

        std::string filename = body.value("filename", "");
        if (filename.empty()) return errJson(400, 400, "缺少视频文件名");

        // 查用户当前点数
        long long currentPoints = 0;
        {
            std::vector<db::Row> rows;
            std::string q = "SELECT points FROM users WHERE id=" + std::to_string(actor.uid);
            if (!guard->conn()->query(q, rows) || rows.empty())
                return errJson(500, 500, "数据库错误");
            try { currentPoints = std::stoll(rows[0].values[0]); } catch (...) {}
        }

        int cost = 10;  // 默认 10 点
        if (currentPoints < cost) {
            return errJson(402, 402, "点数不足，需要 " + std::to_string(cost) + " 点");
        }

        // 扣点
        {
            std::string u = "UPDATE users SET points=" + std::to_string(currentPoints - cost)
                          + " WHERE id=" + std::to_string(actor.uid);
            guard->conn()->exec(u);
        }

        // 写日志
        {
            auto* conn = guard->conn();
            std::string escAccount = db::escape(actor.account);
            std::string escReason = db::escape("观看视频:" + filename);
            std::string sql = "INSERT INTO points_log(user_id,account,delta,balance_after,reason,actor_id) VALUES("
                + std::to_string(actor.uid) + ",'" + escAccount + "'," + std::to_string(-cost) + ","
                + std::to_string(currentPoints - cost) + ",'" + escReason + "'," + std::to_string(actor.uid) + ")";
            conn->exec(sql);
        }

        // 签发一次性播放 token（5 分钟过期），type=video_stream，account 存 filename
        auth::JwtClaims tc;
        tc.uid = std::to_string(actor.uid);
        tc.account = filename;
        tc.type = "video_stream";
        tc.iat = (int64_t)std::time(nullptr);
        tc.exp = tc.iat + 300;  // 5 分钟
        std::string token = guard->jwt()->sign(tc);

        json resp;
        resp["code"] = 0;
        resp["message"] = "ok";
        resp["data"] = {
            {"filename", filename},
            {"cost", cost},
            {"stream_url", "/api/v1/videos/stream?token=" + token}
        };
        return http::Response::json(200, resp.dump());
    });

    // 视频流 → 转发到 video_server（video_server 内部验证 token + 强制 Range）
    router.add("GET", "/api/v1/videos/stream", [guard](const http::Request& req) {
        return forwardToVideo(req, guard);
    });
}

}  // namespace evwang