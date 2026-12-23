#ifndef EVWANG_HTTP_RESPONSE_H
#define EVWANG_HTTP_RESPONSE_H

#include <cerrno>
#include <cstdio>
#include <string>
#include <sys/types.h>
#include <unistd.h>
#include <functional>
#include <utility>
#include <vector>

namespace evwang::http {

// 流式写器：把一次响应的内容按 chunked 分块实时写回客户端（用于 SSE 等逐段下发）。
class StreamWriter {
public:
    explicit StreamWriter(int fd) : fd_(fd) {}
    // 写绝不是 chunked 的原始响应头（状态行 + headers）。返回 false 表示写失败。
    bool writeHeadRaw(const std::string& raw) { return writeRaw(raw); }
    // 写一块（自动加 chunk 长度前缀与 CRLF）
    bool write(const std::string& data) {
        if (data.empty()) return true;
        char len[32];
        std::snprintf(len, sizeof(len), "%zx\r\n", data.size());
        return writeRaw(len) && writeRaw(data) && writeRaw("\r\n");
    }
    // 终结分块（0\r\n\r\n）
    void end() { writeRaw("0\r\n\r\n"); }

private:
    bool writeRaw(const std::string& s) {
        size_t off = 0;
        while (off < s.size()) {
            ssize_t n = ::write(fd_, s.data() + off, s.size() - off);
            if (n < 0) {
                if (errno == EINTR) continue;
                return false;
            }
            if (n == 0) return false;
            off += (size_t)n;
        }
        return true;
    }
    int fd_;
};

struct Response {
    int status = 200;
    std::string content_type = "application/json; charset=utf-8";
    std::string body;
    bool keep_alive = true;
    std::vector<std::pair<std::string, std::string>> extra_headers;
    // 流式模式：为 true 时忽略 body，服务在写响应头后调用 stream_fn(writer) 逐块下发。
    bool stream = false;
    // 手动响应头：为 true 时服务不预写状态行/头部，完全由 stream_fn 自行写出
    // （反向代理需透传上游状态行/内容类型时用）。
    bool manual_head = false;
    std::function<void(StreamWriter&)> stream_fn;

    void setHeader(const std::string& k, const std::string& v) {
        extra_headers.emplace_back(k, v);
    }

    std::string serialize() const;
    static Response json(int status, const std::string& jsonBody);
    static Response ok(const std::string& jsonBody);      // 200
    static Response badRequest(const std::string& msg);    // 400
    static Response unauthorized(const std::string& msg);  // 401
    static Response forbidden(const std::string& msg);     // 403
    static Response notFound(const std::string& msg);      // 404
    static Response conflict(const std::string& msg);      // 409
    static Response serverError(const std::string& msg);   // 500
};

}  // namespace evwang::http

#endif  // EVWANG_HTTP_RESPONSE_H