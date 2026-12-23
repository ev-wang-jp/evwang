#include "net/http_client.h"

#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/ssl.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/socket.h>
#include <sys/time.h>

#include "util/log.h"
#include "util/string.h"

namespace evwang::net {

namespace {

struct Url {
    bool https = false;
    std::string host;
    int port = 0;
    std::string path = "/";
};

bool parseUrl(const std::string& url, Url& u) {
    size_t pos = url.find("://");
    if (pos == std::string::npos) return false;
    std::string scheme = url.substr(0, pos);
    std::string s = url.substr(pos + 3);
    if (scheme == "https") u.https = true;
    else if (scheme != "http") return false;

    size_t slash = s.find('/');
    std::string hostport = slash == std::string::npos ? s : s.substr(0, slash);
    std::string path = slash == std::string::npos ? "/" : s.substr(slash);
    if (path.empty()) path = "/";

    if (!hostport.empty() && hostport[0] == '[') {  // IPv6 括号形式
        size_t close = hostport.find(']');
        if (close == std::string::npos) return false;
        u.host = hostport.substr(1, close - 1);
        std::string rest = hostport.substr(close + 1);
        if (rest.empty()) u.port = u.https ? 443 : 80;
        else if (rest[0] == ':') u.port = std::atoi(rest.c_str() + 1);
        else return false;
    } else {
        size_t colon = hostport.find(':');
        if (colon == std::string::npos) {
            u.host = hostport;
            u.port = u.https ? 443 : 80;
        } else {
            u.host = hostport.substr(0, colon);
            u.port = std::atoi(hostport.c_str() + colon + 1);
        }
    }
    if (u.host.empty() || u.port <= 0) return false;
    u.path = path;
    return true;
}

// 阻塞式读一行（含 '\n'）。EOF 时返回 false（若已收集部分仍返回 false，但不丢）。
bool bioReadLine(BIO* io, std::string& out) {
    out.clear();
    const long maxLine = 1 << 22;  // 4MB 上限防异常响应
    while ((long)out.size() < maxLine) {
        char c;
        int r = BIO_read(io, &c, 1);
        if (r <= 0) {
            if (BIO_should_retry(io)) continue;
            return !out.empty();
        }
        out.push_back(c);
        if (c == '\n') return true;
    }
    return false;
}

// 精确读取 n 字节到 buf。EOF/错误返回 false。
bool bioReadN(BIO* io, std::string& buf, size_t n) {
    size_t have = 0;
    while (have < n) {
        char tmp[8192];
        size_t want = std::min(n - have, sizeof(tmp));
        int r = BIO_read(io, tmp, (int)want);
        if (r <= 0) {
            if (BIO_should_retry(io)) continue;
            return false;
        }
        buf.append(tmp, (size_t)r);
        have += (size_t)r;
        if (buf.size() > (size_t)(1 << 28)) return false;  // 256MB 防护
    }
    return true;
}

// 按传输方式耗尽实体，并把数据回调给调用方 + 累积到 body。
// 返回 false 表示读取过程中出错；*aborted 表示调用方主动中止。
bool drainBody(BIO* io, bool chunked, long contentLength, std::string& body,
               const DataCallback& onData, bool* aborted, bool noBuffer = false) {
    *aborted = false;
    auto emit = [&](const char* d, size_t n) {
        if (onData && !onData(d, n)) { *aborted = true; return false; }
        if (!noBuffer) body.append(d, n);
        return true;
    };
    if (chunked) {
        while (true) {
            std::string sizeLine;
            if (!bioReadLine(io, sizeLine)) return false;
            size_t semi = sizeLine.find(';');
            std::string szPart = semi == std::string::npos ? sizeLine
                                                           : sizeLine.substr(0, semi);
            szPart = str::trim(szPart);
            long sz = std::strtol(szPart.c_str(), nullptr, 16);
            if (sz <= 0) {
                std::string trailing;
                bioReadLine(io, trailing);  // 消费 chunk 结尾 CRLF
                break;
            }
            std::string chunk;
            if (!bioReadN(io, chunk, (size_t)sz)) return false;
            if (!emit(chunk.data(), chunk.size())) break;
            std::string crlf;
            bioReadLine(io, crlf);  // 消费该块后的 CRLF
        }
        return true;
    }
    if (contentLength > 0) {
        std::string chunk;
        if (!bioReadN(io, chunk, (size_t)contentLength)) return false;
        emit(chunk.data(), chunk.size());
        return true;
    }
    // 无长度指示（Connection: close 场景）：读到 EOF 结束
    while (true) {
        char tmp[16384];
        int r = BIO_read(io, tmp, (int)sizeof(tmp));
        if (r <= 0) {
            if (BIO_should_retry(io)) continue;
            break;  // EOF
        }
        if (!emit(tmp, (size_t)r)) break;
    }
    return true;
}

void setFdTimeout(int fd, long ms) {
    if (fd < 0 || ms <= 0) return;
    struct timeval tv {};
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
}

}  // namespace

HttpResp httpRequest(const std::string& method, const std::string& url,
                     const std::vector<Header>& headers, const std::string& body,
                     const DataCallback& onData, long timeoutMs) {
    HttpResp resp;
    Url u;
    if (!parseUrl(url, u)) {
        resp.error = "bad url: " + url;
        return resp;
    }

    SSL_CTX* sslCtx = nullptr;
    SSL* ssl = nullptr;
    BIO* io = nullptr;

    if (u.https) {
        sslCtx = SSL_CTX_new(TLS_client_method());
        if (!sslCtx) {
            resp.error = "SSL_CTX_new failed";
            return resp;
        }
        // 内网工具代理：跳过远端证书校验（避免自签/公司中间盒握手失败）。
        SSL_CTX_set_verify(sslCtx, SSL_VERIFY_NONE, nullptr);
        SSL_CTX_set_default_verify_paths(sslCtx);
        io = BIO_new_ssl_connect(sslCtx);
        BIO_set_conn_hostname(io, (u.host + ":" + std::to_string(u.port)).c_str());
        BIO_set_conn_port(io, std::to_string(u.port).c_str());
        BIO_get_ssl(io, &ssl);
        if (ssl) {
            SSL_set_mode(ssl, SSL_MODE_AUTO_RETRY);
            SSL_set_tlsext_host_name(ssl, u.host.c_str());
        }
    } else {
        io = BIO_new_connect((u.host + ":" + std::to_string(u.port)).c_str());
        BIO_set_conn_hostname(io, u.host.c_str());
        BIO_set_conn_port(io, std::to_string(u.port).c_str());
    }
    if (!io) {
        resp.error = "BIO create failed";
        if (sslCtx) SSL_CTX_free(sslCtx);
        return resp;
    }
    if (BIO_do_connect(io) <= 0) {
        resp.error = "connect failed: " + std::string(ERR_error_string(ERR_get_error(), nullptr));
        goto cleanup;
    }

    if (ssl) {
        int fd = SSL_get_fd(ssl);
        setFdTimeout(fd, timeoutMs);
    }

    // 组装请求
    {
    std::string hdr = method + " " + u.path + " HTTP/1.1\r\n";
    hdr += "Host: " + u.host + ":" + std::to_string(u.port) + "\r\n";
    hdr += "Connection: close\r\n";
    for (const auto& h : headers) hdr += h.first + ": " + h.second + "\r\n";
    if (!body.empty())
        hdr += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    hdr += "\r\n";
    std::string out = hdr + body;
    size_t sent = 0;
    while (sent < out.size()) {
        int w = BIO_write(io, out.data() + sent, (int)(out.size() - sent));
        if (w <= 0) {
            if (BIO_should_retry(io)) continue;
            resp.error = "write failed";
            goto cleanup;
        }
        sent += (size_t)w;
    }

    // 响应头
    std::string line;
    if (!bioReadLine(io, line)) {
        resp.error = "no response head";
        goto cleanup;
    }
    auto parts = str::split(line, ' ');
    if (parts.size() >= 2) resp.status = std::atol(parts[1].c_str());
    while (true) {
        if (!bioReadLine(io, line)) { resp.error = "head not terminated"; goto cleanup; }
        std::string t = str::trim(line);
        if (t.empty()) break;
        size_t colon = t.find(':');
        if (colon == std::string::npos) continue;
        std::string k = str::toLower(str::trim(t.substr(0, colon)));
        std::string v = str::trim(t.substr(colon + 1));
        resp.headers[k] = v;
    }
    resp.ok = true;

    {
        bool chunked = false;
        auto teIt = resp.headers.find("transfer-encoding");
        if (teIt != resp.headers.end() &&
            teIt->second.find("chunked") != std::string::npos)
            chunked = true;
        long cl = 0;
        auto clIt = resp.headers.find("content-length");
        if (clIt != resp.headers.end()) cl = std::atol(clIt->second.c_str());
        bool aborted = false;
        drainBody(io, chunked, cl, resp.body, onData, &aborted);
    }
    }

cleanup:
    if (io) BIO_free_all(io);
    if (sslCtx) SSL_CTX_free(sslCtx);
    return resp;
}

// 流式反向代理：建立连接后，读到响应头即回调 onHead（把状态行/内容类型转给客户端），
// 之后再按可达的分块回调 onData 实时转发；noBuffer 为 true 时不累积原样响应体。
HttpResp httpRequestStream(const std::string& method, const std::string& url,
                           const std::vector<Header>& headers, const std::string& body,
                           const HeadCallback& onHead, const DataCallback& onData,
                           long timeoutMs, bool noBuffer) {
    HttpResp resp;
    Url u;
    if (!parseUrl(url, u)) {
        resp.error = "bad url: " + url;
        return resp;
    }

    SSL_CTX* sslCtx = nullptr;
    SSL* ssl = nullptr;
    BIO* io = nullptr;

    if (u.https) {
        sslCtx = SSL_CTX_new(TLS_client_method());
        if (!sslCtx) {
            resp.error = "SSL_CTX_new failed";
            return resp;
        }
        SSL_CTX_set_verify(sslCtx, SSL_VERIFY_NONE, nullptr);
        SSL_CTX_set_default_verify_paths(sslCtx);
        io = BIO_new_ssl_connect(sslCtx);
        BIO_set_conn_hostname(io, (u.host + ":" + std::to_string(u.port)).c_str());
        BIO_set_conn_port(io, std::to_string(u.port).c_str());
        BIO_get_ssl(io, &ssl);
        if (ssl) {
            SSL_set_mode(ssl, SSL_MODE_AUTO_RETRY);
            SSL_set_tlsext_host_name(ssl, u.host.c_str());
        }
    } else {
        io = BIO_new_connect((u.host + ":" + std::to_string(u.port)).c_str());
        BIO_set_conn_hostname(io, u.host.c_str());
        BIO_set_conn_port(io, std::to_string(u.port).c_str());
    }
    if (!io) {
        resp.error = "BIO create failed";
        if (sslCtx) SSL_CTX_free(sslCtx);
        return resp;
    }
    if (BIO_do_connect(io) <= 0) {
        resp.error = "connect failed: " + std::string(ERR_error_string(ERR_get_error(), nullptr));
        goto cleanup;
    }

    if (ssl) {
        int fd = SSL_get_fd(ssl);
        setFdTimeout(fd, timeoutMs);
    }

    {
        std::string hdr = method + " " + u.path + " HTTP/1.1\r\n";
        hdr += "Host: " + u.host + ":" + std::to_string(u.port) + "\r\n";
        hdr += "Connection: close\r\n";
        for (const auto& h : headers) hdr += h.first + ": " + h.second + "\r\n";
        if (!body.empty())
            hdr += "Content-Length: " + std::to_string(body.size()) + "\r\n";
        hdr += "\r\n";
        std::string out = hdr + body;
        size_t sent = 0;
        while (sent < out.size()) {
            int w = BIO_write(io, out.data() + sent, (int)(out.size() - sent));
            if (w <= 0) {
                if (BIO_should_retry(io)) continue;
                resp.error = "write failed";
                goto cleanup;
            }
            sent += (size_t)w;
        }

        std::string line;
        if (!bioReadLine(io, line)) {
            resp.error = "no response head";
            goto cleanup;
        }
        auto parts = str::split(line, ' ');
        if (parts.size() >= 2) resp.status = std::atol(parts[1].c_str());
        while (true) {
            if (!bioReadLine(io, line)) { resp.error = "head not terminated"; goto cleanup; }
            std::string t = str::trim(line);
            if (t.empty()) break;
            size_t colon = t.find(':');
            if (colon == std::string::npos) continue;
            std::string k = str::toLower(str::trim(t.substr(0, colon)));
            std::string v = str::trim(t.substr(colon + 1));
            resp.headers[k] = v;
        }
        resp.ok = true;

        // 把上游响应头转给调用方（用户据此先写客户端状态行/内容类型）。
        if (onHead && !onHead(resp.status, resp.headers)) {
            // 调用方主动中止后续读取。
            goto cleanup;
        }

        {
            bool chunked = false;
            auto teIt = resp.headers.find("transfer-encoding");
            if (teIt != resp.headers.end() &&
                teIt->second.find("chunked") != std::string::npos)
                chunked = true;
            long cl = 0;
            auto clIt = resp.headers.find("content-length");
            if (clIt != resp.headers.end()) cl = std::atol(clIt->second.c_str());
            bool aborted = false;
            drainBody(io, chunked, cl, resp.body, onData, &aborted, noBuffer);
        }
    }

cleanup:
    if (io) BIO_free_all(io);
    if (sslCtx) SSL_CTX_free(sslCtx);
    return resp;
}

}  // namespace evwang::net