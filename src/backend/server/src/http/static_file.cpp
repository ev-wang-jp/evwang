#include "http/static_file.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

#include "util/string.h"

namespace evwang::http {

std::string staticContentType(const std::string& fileName) {
    const std::string ext = [&]() {
        size_t d = fileName.find_last_of('.');
        return d == std::string::npos ? std::string() : str::toLower(fileName.substr(d));
    }();
    if (ext == ".html") return "text/html; charset=utf-8";
    if (ext == ".js") return "application/javascript; charset=utf-8";
    if (ext == ".css") return "text/css; charset=utf-8";
    if (ext == ".json") return "application/json; charset=utf-8";
    if (ext == ".svg") return "image/svg+xml";
    if (ext == ".png") return "image/png";
    if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
    if (ext == ".gif") return "image/gif";
    if (ext == ".ico") return "image/x-icon";
    if (ext == ".webp") return "image/webp";
    if (ext == ".woff") return "font/woff";
    if (ext == ".woff2") return "font/woff2";
    if (ext == ".ttf") return "font/ttf";
    if (ext == ".wasm") return "application/wasm";
    if (ext == ".map") return "application/json";
    if (ext == ".txt") return "text/plain; charset=utf-8";
    return "application/octet-stream";
}

bool spaFallback(const std::string& root, Response& res) {
    std::ifstream idx(root + "/index.html", std::ios::binary);
    if (!idx) {
        res = Response::notFound(
            R"({"code":404,"message":"not found","data":null})");
        res.content_type = "application/json; charset=utf-8";
        return false;
    }
    std::ostringstream ss;
    ss << idx.rdbuf();
    res.status = 200;
    res.content_type = "text/html; charset=utf-8";
    res.body = ss.str();
    res.setHeader("Cache-Control", "no-cache, no-store, must-revalidate");
    return true;
}

bool serveStaticFile(const std::string& root, const std::string& pathOnly,
                     bool asSpa, Response& res) {
    // 路径净化：仅允许相对安全路径，去掉 query、防 ../ 越界
    std::string rel = pathOnly;
    if (rel.empty() || rel.front() != '/') rel = "/" + rel;
    // 解开已知常见路径段
    std::vector<std::string> segs = str::split(rel, '/');
    std::vector<std::string> clean;
    for (std::string& s : segs) {
        if (s.empty() || s == ".") continue;
        if (s == "..") {
            if (!clean.empty()) clean.pop_back();
            continue;
        }
        clean.push_back(s);
    }
    std::string filePath = root;
    for (const std::string& s : clean) {
        filePath += "/" + s;
    }

    // 目录请求（如根 "/"）不做直接读取，落入下方 SPA 回退 index.html，
    // 避免把目录当作文件打开而返回空 body 的 200。
    std::error_code ec;
    if (std::filesystem::is_directory(filePath, ec)) return spaFallback(root, res);

    std::ifstream in(filePath, std::ios::binary);
    if (in) {
        std::ostringstream ss;
        ss << in.rdbuf();
        res.status = 200;
        res.content_type = staticContentType(filePath);
        res.body = ss.str();
        // index.html 不强缓存（SPA 入口）；带哈希的静态资源（/assets/）强缓存一年
        const bool cacheable = rel.find("/assets/") != std::string::npos;
        res.setHeader("Cache-Control",
                      cacheable ? "public, max-age=31536000, immutable"
                                : "no-cache, no-store, must-revalidate");
        return true;
    }

    // 未找到：SPA 回退 index.html
    if (asSpa) {
        return spaFallback(root, res);
    }
    res = Response::notFound(
        R"({"code":404,"message":"not found","data":null})");
    res.content_type = "application/json; charset=utf-8";
    return false;
}

}  // namespace evwang::http