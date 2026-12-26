#include "video_handler.h"
#include "util/log.h"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <map>

using json = nlohmann::json;
namespace fs = std::filesystem;

namespace evwang {

namespace {

auth::Jwt* g_jwt = nullptr;
std::string g_videosRoot;

struct VideoInfo {
    std::string filename;
    std::string displayName;
    long long size = 0;
    int pointsCost = 10;
};

std::map<std::string, VideoInfo> loadVideoConfig() {
    std::map<std::string, VideoInfo> videos;
    if (!fs::exists(g_videosRoot)) return videos;

    for (auto& entry : fs::directory_iterator(g_videosRoot)) {
        if (!entry.is_regular_file()) continue;
        auto ext = entry.path().extension().string();
        if (ext != ".mp4" && ext != ".MP4") continue;

        VideoInfo info;
        info.filename = entry.path().filename().string();
        info.displayName = entry.path().stem().string();
        info.size = fs::file_size(entry.path());
        info.pointsCost = 10;
        videos[info.filename] = info;
    }
    return videos;
}

int authenticateUser(const http::Request& req) {
    if (!g_jwt) return 0;
    auto authIt = req.headers.find("authorization");
    if (authIt == req.headers.end()) return -1;
    std::string token = authIt->second;
    if (token.substr(0, 7) == "Bearer ") token = token.substr(7);
    auth::JwtClaims claims;
    if (!g_jwt->verify(token, claims)) return -1;
    try { return std::stoi(claims.uid); } catch (...) { return -1; }
}

}  // namespace

void VideoHandler::init(auth::Jwt* jwt, const std::string& videosRoot) {
    g_jwt = jwt;
    g_videosRoot = videosRoot;
}

void VideoHandler::registerRoutes(http::Router& router) {
    using Handler = std::function<http::Response(const http::Request&)>;

    router.add("GET", "/api/v1/videos", Handler([](const http::Request& req) {
        int uid = authenticateUser(req);
        if (uid < 0) return http::Response::json(401, R"({"code":401,"message":"unauthorized"})");

        auto videos = loadVideoConfig();
        json list = json::array();
        for (auto& [name, info] : videos) {
            json v;
            v["id"] = info.filename;
            v["name"] = info.displayName;
            v["size"] = info.size;
            v["points_cost"] = info.pointsCost;
            list.push_back(v);
        }

        json root;
        root["code"] = 0;
        root["data"]["videos"] = list;
        return http::Response::json(200, root.dump());
    }));

    router.add("POST", "/api/v1/videos/play", Handler([](const http::Request& req) {
        int uid = authenticateUser(req);
        if (uid < 0) return http::Response::json(401, R"({"code":401,"message":"unauthorized"})");

        auto body = json::parse(req.body, nullptr, false);
        if (body.is_discarded()) return http::Response::json(400, R"({"code":400,"message":"invalid body"})");

        std::string filename = body.value("filename", "");
        if (filename.empty()) return http::Response::json(400, R"({"code":400,"message":"缺少视频文件名"})");

        auto videos = loadVideoConfig();
        auto it = videos.find(filename);
        if (it == videos.end()) return http::Response::json(404, R"({"code":404,"message":"视频不存在"})");

        // 注意：扣点逻辑由主服务处理（需要访问 users 表），这里只返回播放地址
        // 前端调用主服务的 /api/v1/videos/play，主服务扣费后再转发到这里
        // 为简化，这里直接返回流地址
        json root;
        root["code"] = 0;
        root["data"]["stream_url"] = "/api/v1/videos/stream?filename=" + filename;
        return http::Response::json(200, root.dump());
    }));

    router.add("GET", "/api/v1/videos/stream", Handler([](const http::Request& req) {
        // 从 query 拿一次性播放 token（浏览器 video 标签不会带 Authorization 头）
        std::string token = req.query("token");
        if (token.empty()) return http::Response::json(401, R"({"code":401,"message":"缺少播放凭证"})");

        auth::JwtClaims claims;
        if (!g_jwt || !g_jwt->verify(token, claims)) {
            return http::Response::json(401, R"({"code":401,"message":"播放凭证无效或已过期"})");
        }
        if (claims.type != "video_stream") {
            return http::Response::json(403, R"({"code":403,"message":"凭证类型错误"})");
        }

        // 从 claims.account 取 filename（主服务签发时放进去的）
        std::string filename = claims.account;
        if (filename.empty() || filename.find("..") != std::string::npos) {
            return http::Response::json(400, R"({"code":400,"message":"非法文件名"})");
        }

        auto path = fs::path(g_videosRoot) / filename;
        if (!fs::exists(path) || !fs::is_regular_file(path)) {
            return http::Response::json(404, R"({"code":404,"message":"文件不存在"})");
        }

        // 强制必须带 Range 头：没有 Range 说明是在整文件下载，直接拒绝
        // 例外：带 download=1 参数时允许整文件下载（已在主服务扣费）
        std::string rangeHeader = req.header("Range");
        std::string downloadFlag = req.query("download");
        bool allowDownload = (downloadFlag == "1");
        if ((rangeHeader.empty() || rangeHeader.substr(0, 6) != "bytes=") && !allowDownload) {
            return http::Response::json(403, R"({"code":403,"message":"禁止整文件下载"})");
        }

        long long fileSize = fs::file_size(path);
        std::ifstream file(path, std::ios::binary);
        if (!file) return http::Response::json(500, R"({"code":500,"message":"无法打开文件"})");

        long long start = 0, end = fileSize - 1;
        {
            size_t dash = rangeHeader.find('-');
            if (dash != std::string::npos) {
                try {
                    if (dash > 6) start = std::stoll(rangeHeader.substr(6, dash - 6));
                    if (dash + 1 < rangeHeader.size()) end = std::stoll(rangeHeader.substr(dash + 1));
                } catch (...) {}
            }
        }

        if (start < 0) start = 0;
        if (end >= fileSize) end = fileSize - 1;
        if (start > end) {
            http::Response res;
            res.status = 416;
            return res;
        }

        long long length = end - start + 1;
        file.seekg(start);
        std::string buffer(length, '\0');
        file.read(&buffer[0], length);

        http::Response res;
        if (allowDownload && rangeHeader.empty()) {
            // 整文件下载：200 + attachment，浏览器保存而非播放
            res.status = 200;
            res.headers["Content-Type"] = "video/mp4";
            res.headers["Content-Length"] = std::to_string(fileSize);
            res.headers["Content-Disposition"] = "attachment; filename=\"" + filename + "\"";
        } else {
            // 流式播放：206 Partial Content
            res.status = 206;
            res.headers["Content-Type"] = "video/mp4";
            res.headers["Content-Length"] = std::to_string(length);
            res.headers["Accept-Ranges"] = "bytes";
            res.headers["Content-Range"] = "bytes " + std::to_string(start) + "-" + std::to_string(end) + "/" + std::to_string(fileSize);
        }
        res.body = buffer;
        return res;
    }));
}

}  // namespace evwang