#ifndef EVWANG_HTTP_SERVER_H
#define EVWANG_HTTP_SERVER_H

#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "http/router.h"

namespace evwang::http {

class Server {
public:
    Server(std::string bind, int port, Router router);
    // 阻塞运行
    void run();
    void stop();
    const std::string& bind() const { return bind_; }
    int port() const { return port_; }

private:
    void handleConn(int fd);
    bool readRequest(int fd, Request& req);
    bool writeStreamHead(int fd, const Response& res);
    const std::string& err() const { return err_; }

    std::string bind_;
    int port_;
    Router router_;
    int listen_fd_ = -1;
    volatile bool stop_ = false;
    std::string err_;
};

// 网络网关：一个 Server 对应一个监听站点（端口/类型由 Router 决定），
// 并行运行，共享同一 DB 连接（server.cpp 的全局互斥保证串行安全）。
class Gateway {
public:
    // 新增/重建一个站点；routeFactory 用于为该站点构建 Router。
    void addSite(const std::string& bind, int port, Router router);
    // 全部启动（各自线程），阻塞等待首个站点退出则整体停止。
    void run();
    void stop();
    size_t size() const { return servers_.size(); }

private:
    std::vector<std::shared_ptr<Server>> servers_;
    std::vector<std::thread> threads_;
};

}  // namespace evwang::http

#endif  // EVWANG_HTTP_SERVER_H