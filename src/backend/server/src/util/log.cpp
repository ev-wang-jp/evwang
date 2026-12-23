#include "util/log.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>

namespace evwang::log {

namespace {
std::mutex g_mutex;
std::string g_dir = "logs";
std::string g_level = "logs/evwang.log";
Level g_level_threshold = Level::Info;

const char* levelName(Level l) {
    switch (l) {
        case Level::Trace: return "TRACE";
        case Level::Debug: return "DEBUG";
        case Level::Info:  return "INFO ";
        case Level::Warn:  return "WARN ";
        case Level::Error: return "ERROR";
    }
    return "?????";
}

std::string timestamp() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                  now.time_since_epoch() % 1000).count();
    std::tm tmv;
    std::memset(&tmv, 0, sizeof(tmv));
#if defined(_WIN32)
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    char buf[40];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tmv);
    char out[64];
    std::snprintf(out, sizeof(out), "%s.%03d", buf, (int)ms);
    return out;
}
}  // namespace

void init(const std::string& dir, Level lvl) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_dir = dir;
    g_level_threshold = lvl;
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    g_level = (std::filesystem::path(dir) / "evwang.log").string();
}

void write(Level lvl, const std::string& msg) {
    if (lvl < g_level_threshold) return;
    std::lock_guard<std::mutex> lk(g_mutex);
    std::ofstream out(g_level, std::ios::app);
    if (!out) return;
    out << timestamp() << " [" << levelName(lvl) << "] " << msg << "\n";
}

void info(const std::string& msg)  { write(Level::Info, msg); }
void warn(const std::string& msg)  { write(Level::Warn, msg); }
void error(const std::string& msg) { write(Level::Error, msg); }

}  // namespace evwang::log