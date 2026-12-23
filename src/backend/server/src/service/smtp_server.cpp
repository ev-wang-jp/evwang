#include "service/smtp_server.h"

#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <string>
#include <thread>

#include "service/mail_service.h"
#include "util/log.h"
#include "util/string.h"

namespace evwang {

SmtpServer::SmtpServer(const Config& cfg, db::Conn& conn) : cfg_(cfg), conn_(conn) {}

SmtpServer::~SmtpServer() { stop(); }

// 简单的 RFC 5321 收信：EHLO / AUTH(忽略) / MAIL FROM / RCPT TO / DATA / QUIT
namespace {

const char* kEol = "\r\n";

}  // namespace

static std::string sslRecv(int fd) {
    std::string s;
    char c;
    while (true) {
        ssize_t n = ::recv(fd, &c, 1, 0);
        if (n <= 0) break;
        s += c;
        if (s.size() >= 2 && s[s.size() - 2] == '\r' && s[s.size() - 1] == '\n') break;
        if (s.size() > 512) break;
    }
    return s;
}

static std::string toUpper(const std::string& in) {
    std::string s = in;
    for (auto& c : s) if (c >= 'a' && c <= 'z') c = (char)(c - ('a' - 'A'));
    return s;
}

static void sslSend(int fd, const std::string& s) {
    ::send(fd, s.data(), s.size(), 0);
}

bool SmtpServer::start() {
    listenFd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listenFd_ < 0) { log::error("smtp: socket failed"); return false; }
    int on = 1;
    ::setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(cfg_.smtp.port));
    addr.sin_addr.s_addr = cfg_.smtp.bind == "0.0.0.0" ? INADDR_ANY : htonl(INADDR_LOOPBACK);
    if (::bind(listenFd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        log::error("smtp: bind " + cfg_.smtp.bind + ":" + std::to_string(cfg_.smtp.port) +
                   " failed: " + std::strerror(errno));
        ::close(listenFd_); listenFd_ = -1;
        return false;
    }
    if (::listen(listenFd_, 8) != 0) {
        log::error("smtp: listen failed: " + std::string(std::strerror(errno)));
        ::close(listenFd_); listenFd_ = -1;
        return false;
    }
    running_ = true;
    std::thread([this]() { loop(); }).detach();
    log::info("smtp server listening on " + cfg_.smtp.bind + ":" +
              std::to_string(cfg_.smtp.port));
    return true;
}

void SmtpServer::stop() {
    running_ = false;
    if (listenFd_ >= 0) {
        ::shutdown(listenFd_, SHUT_RDWR);
        ::close(listenFd_);
        listenFd_ = -1;
    }
}

void SmtpServer::loop() {
    while (running_) {
        sockaddr_in peer{};
        socklen_t len = sizeof(peer);
        int fd = ::accept(listenFd_, reinterpret_cast<sockaddr*>(&peer), &len);
        if (fd < 0) {
            if (!running_) break;
            continue;
        }
        handleClient(fd);
        ::close(fd);
    }
}

// 提取 RCPT TO 中的 local part（例如 <zhang@example.local> -> zhang）
static std::string parseMailbox(const std::string& raw) {
    auto lt = raw.find('<');
    auto gt = raw.find('>');
    std::string box = (lt != std::string::npos && gt != std::string::npos)
                          ? raw.substr(lt + 1, gt - lt - 1) : raw;
    auto at = box.find('@');
    if (at != std::string::npos) box = box.substr(0, at);
    return str::trim(box);
}

int SmtpServer::handleClient(int fd) {
    sslSend(fd, std::string("220 evwang.local ESMTP ready") + kEol);
    std::string from;
    std::string recipients;
    std::string subject;
    std::string body;
    bool dataMode = false;

    while (true) {
        std::string line = sslRecv(fd);
        if (line.empty()) return -1;
        line = str::trim(line);
        std::string up = toUpper(line);

        if (dataMode) {
            // 以单个 . 结束
            if (line == ".") {
                dataMode = false;
                if (recipients.empty() || body.empty()) {
                    sslSend(fd, std::string("554 no recipients or empty body") + kEol);
                    continue;
                }
                MailService mail(cfg_, conn_);
                MailMessage m;
                m.from_user = from.empty() ? "unknown" : from;
                m.subject = subject;
                m.body = body;
                bool ok = mail.deliverToInbox(recipients, m);
                sslSend(fd, ok ? std::string("250 OK: queued") + kEol
                               : std::string("451 local error") + kEol);
                continue;
            }
            if (subject.empty()) {
                // 从 Subject 头提取
                if (str::startsWith(line, "Subject:") || str::startsWith(line, "subject:")) {
                    subject = line.substr(line.find(':') + 1);
                    subject = str::trim(subject);
                }
            }
            body += line + "\n";
            continue;
        }

        if (str::startsWith(up, "EHLO") || str::startsWith(up, "HELO")) {
            sslSend(fd, std::string("250-evwang.local" + std::string(kEol) + "250-AUTH PLAIN LOGIN" + std::string(kEol) + "250 OK") + kEol);
        } else if (str::startsWith(up, "AUTH")) {
            // 内部投递无需强校验发信身份，直接接受（本地可信网络）
            sslSend(fd, std::string("235 2.7.0 Authentication successful") + kEol);
        } else if (str::startsWith(up, "MAIL FROM")) {
            from = parseMailbox(line);
            sslSend(fd, std::string("250 sender ok, " + from) + kEol);
        } else if (str::startsWith(up, "RCPT TO")) {
            recipients = parseMailbox(line);
            sslSend(fd, std::string("250 recipient ok, " + recipients) + kEol);
        } else if (str::startsWith(up, "DATA")) {
            dataMode = true;
            subject.clear();
            body.clear();
            sslSend(fd, std::string("354 End data with <CR><LF>.<CR><LF>") + kEol);
        } else if (str::startsWith(up, "QUIT")) {
            sslSend(fd, std::string("221 Bye") + kEol);
            return 0;
        } else if (str::startsWith(up, "RSET")) {
            from.clear(); recipients.clear(); dataMode = false;
            sslSend(fd, std::string("250 Reset ok") + kEol);
        } else if (str::startsWith(up, "NOOP")) {
            sslSend(fd, std::string("250 OK") + kEol);
        } else {
            sslSend(fd, std::string("500 unknown command") + kEol);
        }
    }
    return 0;
}

}  // namespace evwang