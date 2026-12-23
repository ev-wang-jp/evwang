#include "http/server.h"

#include <arpa/inet.h>
#include <poll.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <mutex>
#include <thread>

#include "util/log.h"
#include "util/string.h"

namespace evwang::http {

namespace {
// 数据库连接池目前为单连接（db::Conn，非线程安全）。
// 用一把全局互斥把「派发 handler（含 DB 读写）」串行化，保证共享连接安全；
// 而流式响应的长耗时下发在解锁后于各自连接线程执行，不再阻塞他人。
std::mutex g_dbMutex;

// 单次读取的空闲超时：防止 keep-alive 空闲连接 / 慢速（slowloris）客户端
// 通过阻塞 read 永久占住「每连接一线程」的线程资源。
constexpr int kReadIdleMs = 15000;

// 带空闲超时的读取：先 poll 等待可读再 read，超时/出错返回 <=0。
// 从而把任意连接线程的滞留时间上界设为 kReadIdleMs，避免线程耗尽。
ssize_t recvWithIdle(int fd, char* buf, size_t cap) {
    struct pollfd pfd{};
    pfd.fd = fd;
    pfd.events = POLLIN;
    int pr = ::poll(&pfd, 1, kReadIdleMs);
    if (pr <= 0) return pr;  // 0=超时，<0=错误
    return ::read(fd, buf, cap);
}
}  // namespace

Server::Server(std::string bind, int port, Router router)
    : bind_(std::move(bind)), port_(port), router_(std::move(router)) {}

// ---- 网络网关：并行运行多个监听站点 ----
void Gateway::addSite(const std::string& bind, int port, Router router) {
    servers_.push_back(std::make_shared<Server>(bind, port, std::move(router)));
}

void Gateway::run() {
    for (auto& s : servers_)
        threads_.emplace_back([s] { s->run(); });
    // 等待所有站点线程结束
    for (auto& t : threads_)
        if (t.joinable()) t.join();
}

void Gateway::stop() {
    for (auto& s : servers_) s->stop();
}

void Server::run() {
    listen_fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd_ < 0) {
        err_ = "socket failed";
        log::error(err_);
        return;
    }
    int opt = 1;
    setsockopt(listen_fd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = inet_addr(bind_.c_str());
    addr.sin_port = htons((uint16_t)port_);
    if (::bind(listen_fd_, (sockaddr*)&addr, sizeof(addr)) < 0) {
        err_ = "bind failed: " + bind_ + ":" + std::to_string(port_);
        log::error(err_);
        ::close(listen_fd_);
        listen_fd_ = -1;
        return;
    }
    if (::listen(listen_fd_, 128) < 0) {
        err_ = "listen failed";
        log::error(err_);
        ::close(listen_fd_);
        listen_fd_ = -1;
        return;
    }
    log::info("http server listening on " + bind_ + ":" + std::to_string(port_));

    while (!stop_) {
        // 阻塞 accept 无法被跨线程 close/stop 可靠唤醒，导致 stop() 后 run() 卡死，
        // systemctl 重启/停止也因此无限等待。改用 poll 做带超时的可读轮询：
        // 每次循环最多阻塞 200ms，超时后重新检查 stop_，从而保证停止快速、可控。
        struct pollfd pfd{};
        pfd.fd = listen_fd_;
        pfd.events = POLLIN;
        int pr = ::poll(&pfd, 1, 200);
        if (pr < 0) {
            if (stop_) break;
            continue;
        }
        if (pr == 0) continue;  // 超时，回到循环头检查 stop_

        sockaddr_in client{};
        socklen_t len = sizeof(client);
        int fd = ::accept(listen_fd_, (sockaddr*)&client, &len);
        if (fd < 0) {
            if (stop_) break;
            continue;
        }
        // 每连接一线程，避免长请求（AI/行情/出站代理）阻塞其他请求。
        // DB 访问在 handleConn 内经由 g_dbMutex 串行化，保证单连接安全。
        std::thread([this, fd] { handleConn(fd); }).detach();
    }
    ::close(listen_fd_);
    listen_fd_ = -1;
}

void Server::handleConn(int fd) {
    do {
        try {
            Request req;
            if (!readRequest(fd, req)) break;
            Response res;
            {
                // 串行化 handler 派发（DB 安全），流式长耗时在下发阶段释放锁。
                std::lock_guard<std::mutex> g(g_dbMutex);
                router_.dispatch(req, res);
                // 请求访问日志：每次操作落盘，便于定位 500/502 由哪个接口触发
                log::info("HTTP " + req.method + " " + req.pathOnly +
                          " -> " + std::to_string(res.status));
            }
            if (res.stream) {
                // 流式响应：先写响应头（或由 stream_fn 手动写），再在解锁状态下逐块下发。
                if (!res.manual_head && !writeStreamHead(fd, res)) break;
                StreamWriter writer(fd);
                res.stream_fn(writer);
                if (!res.manual_head) writer.end();  // 手动模式下由 stream_fn 自行终结
                break;  // SSE/代理结束即断开，简化长连接管理
            }
            std::string out = res.serialize();
            (void)::write(fd, out.data(), out.size());
            if (!res.keep_alive) break;
        } catch (const std::exception& ex) {
            // 单接口异常不崩进程：记录后返回 500，避免整个服务被拖垮
            log::error(std::string("unhandled exception in http handler: ") + ex.what());
            Response res;
            res.status = 500;
            std::string out = res.serialize();
            (void)::write(fd, out.data(), out.size());
            break;
        } catch (...) {
            log::error("unknown exception in http handler");
            Response res;
            res.status = 500;
            std::string out = res.serialize();
            (void)::write(fd, out.data(), out.size());
            break;
        }
    } while (!stop_);
    ::close(fd);
}

bool Server::writeStreamHead(int fd, const Response& res) {
    const char* reason = "OK";
    std::string head = std::string("HTTP/1.1 ") + std::to_string(res.status) + " " +
                       reason + "\r\n";
    head += "Content-Type: " + res.content_type + "\r\n";
    head += "Transfer-Encoding: chunked\r\n";
    head += "Connection: keep-alive\r\n";
    head += "Access-Control-Allow-Origin: same-origin\r\n";
    head += "Access-Control-Allow-Headers: Authorization, Content-Type\r\n";
    for (auto& kv : res.extra_headers)
        head += kv.first + ": " + kv.second + "\r\n";
    head += "Cache-Control: no-store\r\n\r\n";
    size_t off = 0;
    while (off < head.size()) {
        ssize_t n = ::write(fd, head.data() + off, head.size() - off);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (n == 0) return false;
        off += (size_t)n;
    }
    return true;
}

bool Server::readRequest(int fd, Request& req) {
    std::string raw;
    std::array<char, 4096> buf{};
    // 先读请求行 + 头部（按 \r\n\r\n 结束），正文按 Content-Length 读
    size_t headerEnd = std::string::npos;
    while (headerEnd == std::string::npos) {
        ssize_t n = recvWithIdle(fd, buf.data(), 4096);
        if (n <= 0) return false;
        raw.append(buf.data(), (size_t)n);
        headerEnd = raw.find("\r\n\r\n");
        if (raw.size() > 1 << 20) return false;  // 防空
    }
    std::string head = raw.substr(0, headerEnd);
    std::string rest = raw.substr(headerEnd + 4);

    // 请求行
    size_t e = head.find("\r\n");
    std::string line = head.substr(0, e);
    std::vector<std::string> parts = str::split(line, ' ');
    if (parts.size() < 2) return false;
    req.method = parts[0];
    req.path = parts[1];
    size_t q = req.path.find('?');
    if (q == std::string::npos) {
        req.pathOnly = req.path;
    } else {
        req.pathOnly = req.path.substr(0, q);
        std::string qs = req.path.substr(q + 1);
        for (auto& kv : str::split(qs, '&')) {
            size_t eq = kv.find('=');
            if (eq == std::string::npos) continue;
            req.query[str::urlDecode(kv.substr(0, eq))] =
                str::urlDecode(kv.substr(eq + 1));
        }
    }

    // 头部
    std::vector<std::string> hLines = str::split(head.substr(e + 2), '\n');
    for (auto& h : hLines) {
        size_t colon = h.find(':');
        if (colon == std::string::npos) continue;
        std::string k = str::toLower(str::trim(h.substr(0, colon)));
        std::string v = str::trim(h.substr(colon + 1));
        if (!v.empty() && v.back() == '\r') v.pop_back();
        if (!k.empty() && k.back() == '\r') k.pop_back();
        req.headers[k] = v;
    }

    // 正文
    long contentLength = 0;
    auto it = req.headers.find("content-length");
    if (it != req.headers.end()) contentLength = std::atol(it->second.c_str());
    if (contentLength > 0) {
        while (rest.size() < (size_t)contentLength) {
            ssize_t n = recvWithIdle(fd, buf.data(), 4096);
            if (n <= 0) break;
            rest.append(buf.data(), (size_t)n);
        }
        req.body = rest.substr(0, (size_t)contentLength);
    }
    return true;
}

void Server::stop() {
    stop_ = true;
    if (listen_fd_ >= 0) ::close(listen_fd_);
}

}  // namespace evwang::http