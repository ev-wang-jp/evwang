#include "handler/sys_handler.h"

#include <cerrno>
#include <cctype>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

#if defined(__linux__)
#include <sys/stat.h>
#include <sys/statvfs.h>
#endif

#include <nlohmann/json.hpp>

#include "db/db_util.h"
#include "repository/service_repo.h"
#include "repository/user_repo.h"
#include "service/sms_service.h"
#include "util/log.h"
#include "util/string.h"

using json = nlohmann::json;

namespace evwang {

namespace fs = std::filesystem;

namespace {

// 前向声明：实现见本文件底部匿名 namespace
bool pidAlive(int pid);
int startDaemon(const std::string& workDir, const std::string& cmd);

std::string servicesRoot(const Config& cfg) {
    return cfg.data_root + "/services";
}

// ---- Linux 系统信息采集 ----
// 读取单个 /proc 整文件（失败返回空）
std::string readProc(const std::string& path) {
#if defined(__linux__)
    std::ifstream in(path);
    if (!in) return "";
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
#else
    (void)path;
    return "";
#endif
}

// CPU 核数（/proc/cpuinfo 中 processor 数目）
int cpuCores() {
    std::string s = readProc("/proc/cpuinfo");
    if (s.empty()) return 0;
    int n = 0;
    size_t pos = 0;
    while ((pos = s.find("processor", pos)) != std::string::npos) {
        ++n;
        pos += 9;
    }
    return n;
}

// 解析 CPU 累计时间: user nice system idle iowait irq softirq steal
bool parseCpuTimes(const std::string& first, unsigned long long& idle,
                   unsigned long long& total) {
    std::istringstream ss(first);
    std::string tag;
    ss >> tag;
    if (tag != "cpu") return false;
    unsigned long long u = 0, n = 0, sy = 0, id = 0, io = 0, ir = 0, si = 0, st = 0;
    ss >> u >> n >> sy >> id >> io >> ir >> si >> st;
    idle = id + io;                       // 空闲 = idle + iowait
    total = u + n + sy + id + io + ir + si + st;  // 全部 CPU 时间总和
    return true;
}

// 从 query 中读取整型参数，失败返回 0
int64_t reqInt(const http::Request& req, const std::string& key) {
    try { return std::stoll(req.queryValue(key)); } catch (...) { return 0; }
}

// 从路径解析资源 id：/api/v1/services/{id}/start
int64_t pathServiceId(const std::string& pathOnly) {
    const std::string pre = "/api/v1/services/";
    if (pathOnly.rfind(pre, 0) != 0) return 0;
    std::string rest = pathOnly.substr(pre.size());
    auto slash = rest.find('/');
    std::string idStr = rest.substr(0, slash);
    try { return std::stoll(idStr); } catch (...) { return 0; }
}

}  // namespace

http::Response SysHandler::stats(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    // 系统监控仅开放 5/6 级（超管恒过）
    if (!g->isSuperAdmin(actor) && !g->requireLevel(actor, 5))
        return guardErr(403, 403, "系统监控需 5 级及以上权限");

    json data;

#if defined(__linux__)
    // CPU 使用率：两次采样
    std::ifstream statFile("/proc/stat");
    std::string line1, line2;
    std::getline(statFile, line1);
    std::this_thread::sleep_for(std::chrono::milliseconds(600));
    std::ifstream statFile2("/proc/stat");
    std::getline(statFile2, line2);
    statFile.close();
    statFile2.close();
    unsigned long long id1 = 0, t1 = 0, id2 = 0, t2 = 0;
    double cpu = 0.0;
    if (parseCpuTimes(line1, id1, t1) && parseCpuTimes(line2, id2, t2) && (t2 - t1) > 0) {
        double totalDelta = (double)(t2 - t1);
        double idleDelta = (double)(id2 - id1);
        cpu = (1.0 - idleDelta / totalDelta) * 100.0;
        if (cpu < 0.0) cpu = 0.0;
        if (cpu > 100.0) cpu = 100.0;
    }

    // 内存（/proc/meminfo）
    std::string meminfo = readProc("/proc/meminfo");
    unsigned long long mtotal = 0, mavail = 0, mused = 0;
    {
        std::istringstream ss(meminfo);
        std::string key;
        unsigned long long val;
        std::string unit;
        while (ss >> key >> val >> unit) {
            if (key == "MemTotal:") mtotal = val;
            if (key == "MemAvailable:") mavail = val;
        }
        mused = mtotal - mavail;
    }

    // 负载
    std::string load = readProc("/proc/loadavg");

    // 磁盘（statvfs 根分区）
    long double dsize = 0, dused = 0, davail = 0;
    {
        struct statvfs sv {};
        if (::statvfs("/", &sv) == 0) {
            long double total = (long double)sv.f_frsize * sv.f_blocks;
            long double avail = (long double)sv.f_frsize * sv.f_bavail;
            dsize = total;
            davail = avail;
            dused = total - avail;
        }
    }

    data["platform"] = "linux";
    data["cpu_cores"] = cpuCores();
    data["cpu_usage"] = std::round(cpu * 10.0) / 10.0;
    data["mem_total"] = mtotal;   // bytes
    data["mem_avail"] = mavail;
    data["mem_used"] = mused;
    data["mem_usage"] = mtotal ? std::round(((double)mused / (double)mtotal * 100.0) * 10.0) / 10.0 : 0.0;
    data["loadavg"] = load;
    data["disk_total"] = dsize;   // bytes
    data["disk_avail"] = davail;
    data["disk_used"] = dused;
    data["disk_usage"] = dsize ? std::round(((double)dused / (double)dsize * 100.0) * 10.0) / 10.0 : 0.0;
    data["hostname"] = "evwang-server";
#else
    data["platform"] = "unsupported";
    data["message"] = "系统监控目前仅支持 Linux 部署";
#endif

    json j;
    j["code"] = 0;
    j["message"] = "ok";
    j["data"] = data;
    return http::Response::ok(j.dump());
}

namespace {

json serviceJson(const ServiceRecord& s) {
    json j;
    j["id"] = s.id;
    j["name"] = s.name;
    j["description"] = s.description;
    j["file_name"] = s.file_name;
    j["exec_cmd"] = s.exec_cmd;
    j["uploader_id"] = s.uploader_id;
    j["uploader_account"] = s.uploader_account;
    j["approver_id"] = s.approver_id;
    j["approver_account"] = s.approver_account;
    j["status"] = s.status;
    j["run_pid"] = s.run_pid;
    j["created_at"] = s.created_at;
    j["approved_at"] = s.approved_at;
    return j;
}

std::string sanitizeName(const std::string& name) {
    std::string out;
    for (char c : name) {
        if (std::isalnum((unsigned char)c) || c == '_' || c == '-') out += c;
    }
    if (out.empty()) return "svc";
    return out;
}

// 文件名净化：仅保留安全字符，防止路径穿越
std::string sanitizeFile(const std::string& f) {
    std::string out;
    for (char c : f) {
        if (std::isalnum((unsigned char)c) || c == '.' || c == '_' || c == '-') out += c;
    }
    if (out.empty()) return "svc.bin";
    return out;
}

// 记录一行操作日志
void logActionOn(db::Conn& conn, int64_t sid, int64_t actor, const std::string& action,
                 const std::string& detail) {
    std::string sql = "INSERT INTO service_logs (service_id,actor_id,action,detail) VALUES (" +
                      std::to_string(sid) + "," + std::to_string(actor) + ",'" +
                      db::escape(conn.raw(), action) + "','" +
                      db::escape(conn.raw(), detail) + "')";
    conn.exec(sql);
}

}  // namespace

void SysHandler::registerRoutes(http::Router& router, Guard* guard) {
    router.add("GET", "/api/v1/sys/stats",
               [guard](const http::Request& r) { return stats(r, guard); });
    router.add("POST", "/api/v1/sms/send",
               [guard](const http::Request& r) { return smsSend(r, guard); });
    // 手动加点由 UserHandler::grantPoints 提供（POST /api/v1/users/grant-points，仅 6 级超管）
}

// ---- 短信验证码下发（真实接入阿里云短信，未配置则回退打桩） ----
http::Response SysHandler::smsSend(const http::Request& req, Guard* g) {
    (void)g;
    // 登录/注册前用户尚无 token，发送验证码不要求登录态；
    // 频率限制在 SmsService::send 内（同一手机号+场景 60 秒一次）。
    json body;
    try { body = json::parse(req.body); } catch (...) { return guardErr(400, 400, "invalid json"); }
    std::string phone = str::trim(body.value("phone", ""));
    if (phone.empty()) return guardErr(400, 400, "phone required");
    if (phone.size() != 11 || phone[0] != '1')
        return guardErr(400, 400, "invalid phone number");
    std::string scene = body.value("scene", "login");

    std::string mockCode;
    std::string reason;
    if (!SmsService::send(phone, scene, mockCode, reason)) {
        if (reason == "frequent")
            return guardErr(429, 429, "sms send too frequent, try again later");
        return guardErr(502, 502, "sms send failed, please try again");
    }

    json j;
    j["code"] = 0; j["message"] = "ok";
    json data;
    data["phone"] = phone;
    data["scene"] = scene;
    data["status"] = "sent";
    if (SmsService::stub()) {
        data["mock_code"] = mockCode;
        data["note"] = "mock sandbox: 短信未真实下发，验证码见 mock_code";
    }
    j["data"] = data;
    return http::Response::ok(j.dump());
}

void ServiceHandler::registerRoutes(http::Router& router, Guard* guard) {
    router.add("GET", "/api/v1/system/services",
               [guard](const http::Request& r) { return systemServices(r, guard); });
    router.add("POST", "/api/v1/services",
               [guard](const http::Request& r) { return create(r, guard); });
    router.add("GET", "/api/v1/services",
               [guard](const http::Request& r) { return list(r, guard); });
    router.add("POST", "/api/v1/services/approve",
               [guard](const http::Request& r) { return approve(r, guard); });
    router.add("POST", "/api/v1/services/",
               [guard](const http::Request& r) {
                   if (r.pathOnly.find("/start") != std::string::npos) return start(r, guard);
                   if (r.pathOnly.find("/stop") != std::string::npos) return stop(r, guard);
                   if (r.pathOnly.find("/replace") != std::string::npos) return replace(r, guard);
                   return guardErr(404, 404, "not found");
               });
    router.add("DELETE", "/api/v1/services/",
               [guard](const http::Request& r) { return remove(r, guard); });
}

// 上传：4/5/6 可上传；4 级需 5 级批准，5 级需另一 5 级（或 6 级）批准，6 级（超管）直接批准并自动守护
http::Response ServiceHandler::create(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    // 服务控制能力：超管 或 大等级 ≥4
    if (!g->isSuperAdmin(actor) && !g->requireLevel(actor, 4))
        return guardErr(403, 403, "服务控制需经理及以上等级");

    // 服务名直接用文件名（净化后），不再单独输入名称，保证唯一且即文件名
    std::string filename = sanitizeFile(str::trim(req.queryValue("filename")));
    std::string name = filename.empty() ? "svc" : filename;
    // 去掉扩展名作为服务名（如 meal_server.bin -> meal_server）
    auto dot = name.find_last_of('.');
    if (dot != std::string::npos) name = name.substr(0, dot);
    std::string description = req.queryValue("description");
    std::string exec_cmd = str::trim(req.queryValue("cmd"));
    if (req.body.empty()) return guardErr(400, 400, "file content required");

    ServiceRepo repo(*g->conn());
    // name 唯一性预查
    if (repo.findByName(name)) return guardErr(409, 409, "服务名已存在（请用替换功能更新）");

    fs::path root = servicesRoot(*g->cfg());
    std::error_code ec;
    fs::create_directories(root, ec);

    // 落盘文件名：服务名 + .bin
    std::string fileKey = name + ".bin";
    fs::path dest = root / fileKey;
    {
        std::ofstream out(dest, std::ios::binary);
        out.write(req.body.data(), (std::streamsize)req.body.size());
        if (!out) {
            log::error("service upload write failed: dest=" + dest.string() +
                       " body=" + std::to_string(req.body.size()) +
                       " err=" + std::strerror(errno));
            return guardErr(500, 500, "file write failed: " + std::string(std::strerror(errno)));
        }
    }
#if defined(__linux__)
    ::chmod(dest.c_str(), 0755);
#endif

    // 缺省启动命令：在工作目录执行落盘后的可执行文件
    if (exec_cmd.empty()) exec_cmd = "./" + fileKey;

    ServiceRecord s;
    s.name = name;
    s.description = description;
    s.file_name = filename;
    s.file_key = fileKey;
    s.exec_cmd = exec_cmd;
    s.uploader_id = actor.uid;
    // 超管(6) 上传直接生效并自动守护；其余进入 pending 待批
    s.status = g->isSuperAdmin(actor) ? ServiceRepo::StApproved() : ServiceRepo::StPending();
    int64_t id = repo.create(s);
    if (id <= 0) {
        log::error("service upload db failed: name=" + name + " err=" + repo.err());
        fs::remove(dest, ec);
        return guardErr(500, 500, "db failed: " + repo.err());
    }

    logActionOn(*g->conn(), id, actor.uid, "upload",
                "upload " + filename + " (pending=" +
                    std::string(s.status == ServiceRepo::StPending() ? "yes" : "no") + ")");
    log::info("service uploaded: " + name);

    // 超管上传：自动作为守护进程启动
    int autoPid = 0;
    if (s.status == ServiceRepo::StApproved()) {
        std::string cmd = exec_cmd;
        if (cmd.find("--data-root") == std::string::npos && !g->cfg()->data_root.empty())
            cmd += " --data-root '" + g->cfg()->data_root + "'";
        int pid = startDaemon(root.string(), cmd);
        if (pid > 0) {
            repo.updateStatus(id, ServiceRepo::StRunning(), pid);
            autoPid = pid;
            logActionOn(*g->conn(), id, actor.uid, "auto-start", "pid=" + std::to_string(pid));
            log::info("service auto-started: " + name + " pid=" + std::to_string(pid));
        } else {
            repo.updateStatus(id, ServiceRepo::StError(), 0);
            logActionOn(*g->conn(), id, actor.uid, "error", "auto-start failed");
        }
    }

    json j;
    j["code"] = 0;
    j["message"] = s.status == ServiceRepo::StApproved()
                       ? (autoPid > 0 ? "ok (auto-started)" : "ok (auto-start failed)")
                       : "ok (pending approval)";
    j["data"] = json{{"id", id}, {"status", s.status}, {"pid", autoPid}};
    return http::Response::ok(j.dump());
}

http::Response ServiceHandler::list(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    // 服务一览：5/6 可见全部；4 级可见自己上传的以及所有已批准（运行中的）
    if (!g->isSuperAdmin(actor) && !g->requireLevel(actor, 4))
        return guardErr(403, 403, "服务控制需经理及以上等级");

    ServiceRepo repo(*g->conn());
    auto all = repo.listAll();
    // 表未创建/无数据时不视为错误：返回空列表（尚未上传任何服务）
    json arr = json::array();
    for (auto& s : all) {
        // 进程存活校验：DB 说 running 但实际进程已死 -> 标记 stopped
        if (s.status == ServiceRepo::StRunning() && !pidAlive(s.run_pid)) {
            repo.updateStatus(s.id, ServiceRepo::StStopped(), 0);
            s.status = ServiceRepo::StStopped();
            s.run_pid = 0;
            log::info("service " + s.name + " detected dead (pid=" +
                      std::to_string(s.run_pid) + "), marked stopped");
        }
        // 4 级：只看自己的 + 已批准/运行中的
        if (!g->isSuperAdmin(actor) && actor.main_level == 4) {
            if (s.uploader_id != actor.uid &&
                s.status != ServiceRepo::StApproved() && s.status != ServiceRepo::StRunning())
                continue;
        }
        // 5/6/超管：全部可见
        arr.push_back(serviceJson(s));
    }
    json j;
    j["code"] = 0;
    j["message"] = "ok";
    j["data"] = arr;
    return http::Response::ok(j.dump());
}

// 批准：4 级上传的由任意 5 级批准；5 级上传的由另一 5 级（或 6 级）批准；不能批准自己
http::Response ServiceHandler::approve(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    // 仅 5/6（超管）可批准
    if (!g->isSuperAdmin(actor) && !g->requireLevel(actor, 5))
        return guardErr(403, 403, "仅 5 级及以上可批准");

    int64_t id = reqInt(req, "id");
    if (id <= 0) return guardErr(400, 400, "bad id");

    ServiceRepo repo(*g->conn());
    auto s = repo.findById(id);
    if (!s) return guardErr(404, 404, "not found");
    if (s->status != ServiceRepo::StPending())
        return guardErr(409, 409, "该服务已处理过（当前状态: " + s->status + "）");
    // 不能批准自己上传的服务
    if (s->uploader_id == actor.uid)
        return guardErr(403, 403, "不能批准自己上传的服务");

    if (!repo.approve(id, actor.uid))
        return guardErr(500, 500, "db failed");
    logActionOn(*g->conn(), id, actor.uid, "approve", "approved by " + actor.account);
    log::info("service approved: " + s->name);

    // 批准后自动作为守护进程启动
    fs::path root = servicesRoot(*g->cfg());
    std::string cmd = s->exec_cmd;
    if (cmd.find("--data-root") == std::string::npos && !g->cfg()->data_root.empty())
        cmd += " --data-root '" + g->cfg()->data_root + "'";
    int pid = startDaemon(root.string(), cmd);
    if (pid > 0) {
        repo.updateStatus(id, ServiceRepo::StRunning(), pid);
        logActionOn(*g->conn(), id, actor.uid, "auto-start", "pid=" + std::to_string(pid));
        log::info("service auto-started after approval: " + s->name);
    } else {
        repo.updateStatus(id, ServiceRepo::StError(), 0);
        logActionOn(*g->conn(), id, actor.uid, "error", "auto-start after approval failed");
    }

    json j;
    j["code"] = 0;
    j["message"] = pid > 0 ? "ok (auto-started)" : "ok (auto-start failed)";
    j["data"] = json{{"pid", pid}};
    return http::Response::ok(j.dump());
}

namespace {

// 进程是否存活：通过 kill(pid, 0) 探测，不发送信号
bool pidAlive(int pid) {
#if defined(__linux__)
    if (pid <= 0) return false;
    return ::kill(pid, 0) == 0;
#else
    (void)pid;
    return false;
#endif
}

int startDaemon(const std::string& workDir, const std::string& cmd) {
#if defined(__linux__)
    std::string full = "cd '" + workDir + "' && setsid nohup " + cmd + " >/dev/null 2>&1 & echo $!";
    FILE* p = ::popen(full.c_str(), "r");
    if (!p) return -1;
    char buf[64] = {0};
    if (::fgets(buf, sizeof(buf), p)) {
        ::pclose(p);
        try {
            return std::stoi(std::string(buf));
        } catch (...) {
            return -1;
        }
    }
    ::pclose(p);
    return -1;
#else
    (void)workDir; (void)cmd;
    return -1;
#endif
}

int stopDaemon(int pid) {
#if defined(__linux__)
    if (pid <= 0) return -1;
    if (::kill(pid, SIGTERM) != 0) return -1;
    return 0;
#else
    (void)pid;
    return -1;
#endif
}

}  // namespace

http::Response ServiceHandler::start(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor) && !g->requireLevel(actor, 4))
        return guardErr(403, 403, "服务控制需经理及以上等级");
    int64_t id = pathServiceId(req.pathOnly);
    if (id <= 0) return guardErr(400, 400, "bad id");

    ServiceRepo repo(*g->conn());
    auto s = repo.findById(id);
    if (!s) return guardErr(404, 404, "not found");
    // 越权防护：4 级只能启停自己上传的服务；5/6（及超管）可启停任意已批准服务
    bool isLevel5 = g->isSuperAdmin(actor) || actor.main_level >= 5;
    if (!isLevel5 && s->uploader_id != actor.uid)
        return guardErr(403, 403, "只能控制自己上传的服务");
    if (s->status != ServiceRepo::StApproved() && s->status != ServiceRepo::StStopped() &&
        s->status != ServiceRepo::StError())
        return guardErr(409, 409, "服务尚未批准，无法启动");

    fs::path dir = servicesRoot(*g->cfg());
    // workdir 应为服务文件所在目录，确保 ./<fileKey> 可解析
    std::string cmd = s->exec_cmd;
    if (cmd.find("--data-root") == std::string::npos && !g->cfg()->data_root.empty())
        cmd += " --data-root '" + g->cfg()->data_root + "'";
    int pid = startDaemon(dir.string(), cmd);
    if (pid <= 0) {
        repo.updateStatus(id, ServiceRepo::StError(), 0);
        logActionOn(*g->conn(), id, actor.uid, "error", "start failed");
        return guardErr(500, 500, "启动失败");
    }
    repo.updateStatus(id, ServiceRepo::StRunning(), pid);
    logActionOn(*g->conn(), id, actor.uid, "start", "pid=" + std::to_string(pid));
    log::info("service started: " + s->name);
    json j;
    j["code"] = 0; j["message"] = "ok"; j["data"] = json{{"pid", pid}};
    return http::Response::ok(j.dump());
}

http::Response ServiceHandler::stop(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor) && !g->requireLevel(actor, 4))
        return guardErr(403, 403, "服务控制需经理及以上等级");
    int64_t id = pathServiceId(req.pathOnly);
    if (id <= 0) return guardErr(400, 400, "bad id");

    ServiceRepo repo(*g->conn());
    auto s = repo.findById(id);
    if (!s) return guardErr(404, 404, "not found");
    // 越权防护：4 级只能启停自己上传的服务；5/6（及超管）可启停任意
    bool isLevel5 = g->isSuperAdmin(actor) || actor.main_level >= 5;
    if (!isLevel5 && s->uploader_id != actor.uid)
        return guardErr(403, 403, "只能控制自己上传的服务");

    stopDaemon(s->run_pid);
    repo.updateStatus(id, ServiceRepo::StStopped(), 0);
    logActionOn(*g->conn(), id, actor.uid, "stop", "stopped");
    log::info("service stopped: " + s->name);
    json j;
    j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

// 列出 Linux 系统上已有的 systemd 服务（systemctl list-units）
http::Response ServiceHandler::remove(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor) && !g->requireLevel(actor, 4))
        return guardErr(403, 403, "服务控制需经理及以上等级");
    int64_t id = pathServiceId(req.pathOnly);
    if (id <= 0) return guardErr(400, 400, "bad id");

    ServiceRepo repo(*g->conn());
    auto s = repo.findById(id);
    if (!s) return guardErr(404, 404, "not found");
    // 越权防护：4 级只能删除自己上传的服务；5/6（及超管）可删除任意
    bool isLevel5 = g->isSuperAdmin(actor) || actor.main_level >= 5;
    if (!isLevel5 && s->uploader_id != actor.uid)
        return guardErr(403, 403, "只能删除自己上传的服务");

    // 运行中先终止进程，再删除记录与落盘文件，实现彻底卸载
    if (s->status == ServiceRepo::StRunning())
        stopDaemon(s->run_pid);

    if (!repo.remove(id))
        return guardErr(500, 500, "db failed");

    std::error_code ec;
    fs::remove(servicesRoot(*g->cfg()) + "/" + s->file_key, ec);

    logActionOn(*g->conn(), id, actor.uid, "uninstall", "uninstalled " + s->name);
    log::info("service uninstalled: " + s->name);
    json j;
    j["code"] = 0; j["message"] = "ok"; j["data"] = nullptr;
    return http::Response::ok(j.dump());
}

http::Response ServiceHandler::systemServices(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor) && !g->requireLevel(actor, 4))
        return guardErr(403, 403, "服务控制需经理及以上等级");

    json arr = json::array();
#if defined(__linux__)
    // 只列出 .service 单元，处于 active 或加载失败等状态
    const char* cmd =
        "systemctl list-units --type=service --all --no-legend --no-pager --plain";
    FILE* p = ::popen(cmd, "r");
    if (!p) return guardErr(500, 500, "无法执行 systemctl");
    char line[1024];
    while (::fgets(line, sizeof(line), p)) {
        std::string s = str::trim(line);  // 去首尾空白
        if (s.empty()) continue;
        // systemctl 输出：UNIT LOAD ACTIVE SUB DESCRIPTION（列间空格分隔，DESCRIPTION 可能含空格）
        size_t sp = s.find(' ');
        if (sp == std::string::npos) continue;
        std::string unit = s.substr(0, sp);
        std::string rest = s.substr(sp + 1);
        // 从 rest 中依次取 LOAD ACTIVE SUB
        auto nextTok = [&](std::string& r) {
            size_t i = 0; while (i < r.size() && r[i] == ' ') i++;
            size_t j = i; while (j < r.size() && r[j] != ' ') j++;
            std::string t = r.substr(i, j - i);
            r = (j < r.size()) ? r.substr(j) : "";
            return t;
        };
        std::string load = nextTok(rest);
        std::string active = nextTok(rest);
        std::string sub = nextTok(rest);
        std::string desc = str::trim(rest);
        // 仅保留 .service 单元，跳过 header
        if (unit.find(".service") == std::string::npos) continue;
        if (active.empty() || active == "LOAD" || load == "UNIT") continue;
        json o;
        o["unit"] = unit;
        o["load"] = load;
        o["active"] = active;
        o["sub"] = sub;
        o["description"] = desc;
        arr.push_back(std::move(o));
    }
    ::pclose(p);
#else
    (void)req; (void)g;
#endif
    json j;
    j["code"] = 0; j["message"] = "ok"; j["data"] = arr;
    return http::Response::ok(j.dump());
}

// 替换服务文件：停旧进程 -> 写新文件 -> 重启守护
http::Response ServiceHandler::replace(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor) && !g->requireLevel(actor, 5))
        return guardErr(403, 403, "替换服务需 5 级及以上权限");
    int64_t id = pathServiceId(req.pathOnly);
    if (id <= 0) return guardErr(400, 400, "bad id");
    if (req.body.empty()) return guardErr(400, 400, "file content required");

    ServiceRepo repo(*g->conn());
    auto s = repo.findById(id);
    if (!s) return guardErr(404, 404, "not found");

    // 1. 停止旧进程（如果还在跑）
    if (s->status == ServiceRepo::StRunning() && pidAlive(s->run_pid)) {
        stopDaemon(s->run_pid);
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
    }

    // 2. 写新文件（覆盖原落盘文件）
    fs::path root = servicesRoot(*g->cfg());
    fs::path dest = root / s->file_key;
    {
        std::ofstream out(dest, std::ios::binary | std::ios::trunc);
        out.write(req.body.data(), (std::streamsize)req.body.size());
        if (!out) {
            return guardErr(500, 500, "file write failed");
        }
    }
#if defined(__linux__)
    ::chmod(dest.c_str(), 0755);
#endif

    // 3. 重启守护进程
    std::string cmd = s->exec_cmd;
    if (cmd.find("--data-root") == std::string::npos && !g->cfg()->data_root.empty())
        cmd += " --data-root '" + g->cfg()->data_root + "'";
    int pid = startDaemon(root.string(), cmd);
    if (pid > 0) {
        repo.updateStatus(id, ServiceRepo::StRunning(), pid);
        logActionOn(*g->conn(), id, actor.uid, "replace", "replaced, new pid=" + std::to_string(pid));
        log::info("service replaced: " + s->name + " new pid=" + std::to_string(pid));
        json j;
        j["code"] = 0; j["message"] = "ok";
        j["data"] = json{{"pid", pid}};
        return http::Response::ok(j.dump());
    } else {
        repo.updateStatus(id, ServiceRepo::StError(), 0);
        logActionOn(*g->conn(), id, actor.uid, "error", "replace restart failed");
        return guardErr(500, 500, "替换后启动失败");
    }
}

// main_server 启动时自动拉起所有已批准的守护进程（服务器重启后自动恢复）
void ServiceHandler::bootRecovery(db::Conn& conn, const Config& cfg) {
#if defined(__linux__)
    log::info("bootRecovery: checking approved services...");
    ServiceRepo repo(conn);
    auto all = repo.listAll();
    for (auto& s : all) {
        // 只恢复已批准或运行中的服务
        if (s.status != ServiceRepo::StApproved() && s.status != ServiceRepo::StRunning())
            continue;
        // 进程还活着就不用动
        if (s.status == ServiceRepo::StRunning() && pidAlive(s.run_pid)) {
            log::info("bootRecovery: " + s.name + " already running (pid=" +
                      std::to_string(s.run_pid) + ")");
            continue;
        }
        // 进程已死或未启动：重新拉起
        fs::path root = servicesRoot(cfg);
        std::string cmd = s.exec_cmd;
        if (cmd.find("--data-root") == std::string::npos && !cfg.data_root.empty())
            cmd += " --data-root '" + cfg.data_root + "'";
        int pid = startDaemon(root.string(), cmd);
        if (pid > 0) {
            repo.updateStatus(s.id, ServiceRepo::StRunning(), pid);
            log::info("bootRecovery: started " + s.name + " pid=" + std::to_string(pid));
        } else {
            repo.updateStatus(s.id, ServiceRepo::StError(), 0);
            log::error("bootRecovery: failed to start " + s.name);
        }
    }
#else
    (void)conn; (void)cfg;
#endif
}

}  // namespace evwang