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
#include "meal_handler.h"
#include "util/log.h"

namespace fs = std::filesystem;

namespace evwang {

namespace {
std::atomic<bool> g_stop{false};
void onSignal(int) { g_stop = true; }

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

void ensureResDir(const std::string& resRoot) {
    std::vector<std::string> subdirs = {"ingredients", "seasonings", "dishes"};
    for (const auto& d : subdirs) {
        fs::path p = fs::path(resRoot) / d;
        if (!fs::exists(p)) {
            std::error_code ec;
            fs::create_directories(p, ec);
            if (ec) std::cerr << "meal_server: mkdir failed: " << p << " " << ec.message() << "\n";
        }
    }
}

}  // namespace

int run(int port, const std::string& bind, const std::string& dataRoot,
        const std::string& jwtSecret, const std::string& mealRes) {
    if (!dataRoot.empty()) log::init(dataRoot + "/logs", log::Level::Info);

    const std::string dbDir = dataRoot.empty() ? "db/meal" : (dataRoot + "/db/meal");
    if (!db::Engine::instance().open(dbDir)) {
        std::cerr << "meal_server: open db failed: "
                  << db::Engine::instance().err() << "\n";
        return 1;
    }

    std::string resRoot = mealRes;
    if (resRoot.empty()) {
        resRoot = dbDir;  // 餐饮所有资源统一放 db/meal/ 下（图片 + 菜谱 + 数据库表）
    }
    ensureResDir(resRoot);
    std::cout << "meal_server: resRoot = " << resRoot << "\n";

    std::unique_ptr<auth::Jwt> jwt;
    if (!jwtSecret.empty())
        jwt = std::make_unique<auth::Jwt>(jwtSecret);
    // 菜谱数据 cookbook.md 与数据库表、图片同放 db/meal/ 下，一个目录管完
    std::string cookbookPath = resRoot + "/cookbook.md";
    MealHandler::init(jwt.get(), resRoot, cookbookPath);

    http::Router router;
    MealHandler::registerRoutes(router);

    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);

    http::Gateway gateway;
    gateway.addSite(bind, port, std::move(router));

    log::info("meal_server listening on " + bind + ":" + std::to_string(port)
              + " (db=" + dbDir + ", res=" + resRoot + ", cookbook=" + cookbookPath + ")");
    std::thread srv([&]() { gateway.run(); });

    while (!g_stop) std::this_thread::sleep_for(std::chrono::seconds(1));
    gateway.stop();
    if (srv.joinable()) srv.join();
    db::Engine::instance().persistAll();
    log::info("meal_server stopped");
    return 0;
}

}  // namespace evwang

int main(int argc, char** argv) {
    int port = 8002;
    bool portSet = false;
    std::string bind = "0.0.0.0";
    std::string dataRoot = "/home/user/data";
    std::string jwtSecret;
    std::string mealRes;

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
        } else if (a == "--meal-res") {
            mealRes = next();
        } else if (a == "--help" || a == "-h") {
            std::cout << "meal_server [--port 8002] [--bind 0.0.0.0]"
                         " [--data-root /home/user/data] [--jwt-secret xxx]"
                         " [--meal-res /path/to/meal/res]\n";
            std::cout << "  meal-res: 食材/调料/菜品图片 + cookbook.md 的目录\n";
            return 0;
        }
    }

    if (!portSet) {
        std::string cfg = dataRoot + "/config/config.conf";
        std::string fromCfg = evwang::readConfigValue(cfg, "http.meal_port");
        if (!fromCfg.empty()) {
            try { port = std::stoi(fromCfg); } catch (...) {}
        }
    }
    if (port <= 0 || port > 65535) {
        std::cerr << "invalid port\n";
        return 1;
    }

    if (jwtSecret.empty()) {
        std::string cfg = dataRoot + "/config/config.conf";
        std::string fromCfg = evwang::readConfigValue(cfg, "jwt_secret");
        if (!fromCfg.empty()) {
            jwtSecret = fromCfg;
            std::cout << "meal_server: jwt_secret loaded from " << cfg << "\n";
        } else {
            std::cerr << "meal_server: WARNING: no --jwt-secret and no jwt_secret in "
                      << cfg << "; auth disabled (all requests map to guest)\n";
        }
    }

    if (mealRes.empty()) {
        std::string cfg = dataRoot + "/config/config.conf";
        std::string fromCfg = evwang::readConfigValue(cfg, "meal_res");
        if (!fromCfg.empty()) mealRes = fromCfg;
    }

    return evwang::run(port, bind, dataRoot, jwtSecret, mealRes);
}