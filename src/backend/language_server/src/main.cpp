#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <atomic>
#include <thread>
#include <chrono>
#include <memory>
#include <string>

#include "auth/jwt.h"
#include "db/engine.h"
#include "http/router.h"
#include "http/server.h"
#include "language_handler.h"
#include "util/log.h"

namespace evwang {

namespace {
std::atomic<bool> g_stop{false};
void onSignal(int) { g_stop = true; }

// 从主服务配置文件提取某个 key 的值（简化 key = value 解析，与主服务 Config::load 一致）。
// 用于 Web 上传部署：启动命令默认不带 --jwt-secret，此时自动与主服务共享同一份密钥。
std::string readConfigValue(const std::string& configPath, const std::string& targetKey) {
    std::ifstream in(configPath);
    if (!in) return "";
    std::string line;
    while (std::getline(in, line)) {
        size_t start = line.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) continue;
        if (line[start] == '#') continue;
        size_t eq = line.find('=', start);
        if (eq == std::string::npos) continue;
        std::string key = line.substr(start, eq - start);
        key = key.substr(0, key.find_last_not_of(" \t\r\n") + 1);
        if (key != targetKey) continue;
        std::string val = line.substr(eq + 1);
        val = val.substr(val.find_first_not_of(" \t\r\n"));
        size_t end = val.find_last_not_of(" \t\r\n");
        val = end == std::string::npos ? "" : val.substr(0, end + 1);
        if (val.size() >= 2 && val.front() == '"' && val.back() == '"')
            val = val.substr(1, val.size() - 2);
        return val;
    }
    return "";
}
}  // namespace

int run(int port, const std::string& bind, const std::string& dataRoot,
        const std::string& jwtSecret) {
    if (!dataRoot.empty()) log::init(dataRoot + "/logs", log::Level::Info);

    // 语言服务独立数据目录：<root>/db/lang，与主服务数据互不干扰
    const std::string dbDir = dataRoot.empty() ? "db/lang" : (dataRoot + "/db/lang");
    if (!db::Engine::instance().open(dbDir)) {
        std::cerr << "language_server: open db failed: "
                  << db::Engine::instance().err() << "\n";
        return 1;
    }

    std::unique_ptr<auth::Jwt> jwt;
    if (!jwtSecret.empty())
        jwt = std::make_unique<auth::Jwt>(jwtSecret);
    LanguageHandler::init(jwt.get());

    http::Router router;
    LanguageHandler::registerRoutes(router);

    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);

    http::Gateway gateway;
    gateway.addSite(bind, port, std::move(router));

    log::info("language_server listening on " + bind + ":" + std::to_string(port)
              + " (db=" + dbDir + ")");
    std::thread srv([&]() { gateway.run(); });

    while (!g_stop) std::this_thread::sleep_for(std::chrono::seconds(1));
    gateway.stop();
    if (srv.joinable()) srv.join();
    db::Engine::instance().persistAll();
    log::info("language_server stopped");
    return 0;
}

}  // namespace evwang

int main(int argc, char** argv) {
    int port = 8001;
    bool portSet = false;
    std::string bind = "0.0.0.0";
    std::string dataRoot = "/home/user/data";
    std::string jwtSecret;

    // 用法: language_server [--port 8001] [--bind 0.0.0.0] [--data-root /home/user/data] [--jwt-secret xxx]
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> std::string {
            std::string v;
            if (i + 1 < argc) v = argv[++i];
            return v;
        };
        if (a == "--port") {
            try { port = std::stoi(next()); portSet = true; } catch (...) {}
        } else if (a == "--bind") {
            bind = next();
        } else if (a == "--data-root") {
            dataRoot = next();
        } else if (a == "--jwt-secret") {
            jwtSecret = next();
        } else if (a == "--help" || a == "-h") {
            std::cout << "language_server [--port 8001] [--bind 0.0.0.0]"
                         " [--data-root /home/user/data] [--jwt-secret xxx]\n";
            return 0;
        }
    }

    // 未显式传 --port 时，从主服务配置读取 http.language_port，与主服务代理目标保持一致。
    // 这样改端口只动 config.conf 一处，Web 上传时启动命令留空即可。
    if (!portSet) {
        std::string cfg = dataRoot + "/config/config.conf";
        std::string fromCfg = evwang::readConfigValue(cfg, "http.language_port");
        if (!fromCfg.empty()) {
            try { port = std::stoi(fromCfg); } catch (...) {}
        }
    }
    if (port <= 0 || port > 65535) {
        std::cerr << "invalid port\n";
        return 1;
    }

    // Web 上传部署时启动命令默认不带 --jwt-secret：自动从主服务配置读取共享密钥，
    // 确保 main_server 签发的 JWT 在 language_server 侧可校验。
    if (jwtSecret.empty()) {
        std::string cfg = dataRoot + "/config/config.conf";
        std::string fromCfg = evwang::readConfigValue(cfg, "jwt_secret");
        if (!fromCfg.empty()) {
            jwtSecret = fromCfg;
            std::cout << "language_server: jwt_secret loaded from " << cfg << "\n";
        } else {
            std::cerr << "language_server: WARNING: no --jwt-secret and no jwt_secret in "
                      << cfg << "; auth disabled (all requests map to guest)\n";
        }
    }
    return evwang::run(port, bind, dataRoot, jwtSecret);
}