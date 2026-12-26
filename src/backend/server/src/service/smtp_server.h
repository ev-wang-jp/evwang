#ifndef EVWANG_SMTP_SERVER_H
#define EVWANG_SMTP_SERVER_H

#include <atomic>
#include <string>

#include "config/config.h"
#include "db/engine_conn.h"

namespace evwang {

// 自建内部邮局的 SMTP 收信端：监听 25 端口，接收本地 SMTP 会话，
// 把投递给内部账号的邮件落库（deliverToInbox）。
class SmtpServer {
public:
    SmtpServer(const Config& cfg, db::Conn& conn);
    ~SmtpServer();

    // 启动监听（独立线程），返回是否成功绑定端口
    bool start();
    void stop();
    bool running() const { return running_.load(); }

private:
    void loop();        // accept 循环
    int  handleClient(int fd);  // 处理一个 SMTP 会话，返回 0 或错误

    const Config& cfg_;
    db::Conn& conn_;    // 复用主连接（会话短、串行处理）
    std::atomic<bool> running_{false};
    int listenFd_ = -1;
};

}  // namespace evwang

#endif  // EVWANG_SMTP_SERVER_H