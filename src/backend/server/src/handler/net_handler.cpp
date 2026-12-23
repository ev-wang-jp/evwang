#include "handler/net_handler.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>

#include <nlohmann/json.hpp>

#include "db/db_util.h"
#include "repository/network_repo.h"
#include "repository/user_repo.h"
#include "util/log.h"
#include "util/string.h"

using json = nlohmann::json;

namespace evwang {

namespace {

// 校验一个站点字段是否合法
bool validateSite(const NetworkSite& s, std::string& err) {
    if (s.name.empty() || s.name.size() > 64) { err = "name required (<=64)"; return false; }
    if (s.type != "static" && s.type != "proxy" && s.type != "api") {
        err = "type must be static/proxy/api"; return false;
    }
    if (s.port <= 0 || s.port > 65535) { err = "port invalid"; return false; }
    if (s.bind.find('.') == std::string::npos && s.bind != "localhost") {
        err = "bind must be an IP or 0.0.0.0"; return false;
    }
    if (s.type == "static" && s.root_path.empty()) { err = "static site requires root_path"; return false; }
    if (s.type == "proxy" && (s.target.empty() || s.target == "-")) {
        err = "proxy site requires target (http://host:port)"; return false;
    }
    return true;
}

void fillResponse(json& j, const NetworkSite& s) {
    j["id"] = s.id;
    j["name"] = s.name;
    j["type"] = s.type;
    j["bind"] = s.bind;
    j["port"] = s.port;
    j["root_path"] = s.root_path;
    j["spa"] = s.spa;
    j["target"] = s.target;
    j["enabled"] = s.enabled;
}

// 执行 shell 命令（合并 stderr），返回是否成功
bool runCmd(const std::string& cmd, std::string& out) {
    out.clear();
    FILE* p = popen((cmd + " 2>&1").c_str(), "r");
    if (!p) return false;
    char buf[512];
    while (fgets(buf, sizeof(buf), p)) out += buf;
    int rc = pclose(p);
    return rc == 0;
}

// 检测系统防火墙后端（firewalld / iptables / nftables）
std::string firewallBackend() {
    std::string out;
    if (runCmd("command -v firewall-cmd", out) && !out.empty()) return "firewalld";
    if (runCmd("command -v iptables", out) && !out.empty()) return "iptables";
    if (runCmd("command -v nft", out) && !out.empty()) return "nftables";
    return "none";
}

// 在系统防火墙放行/关闭端口（best-effort，失败原因写入 err）
bool applyFirewall(int port, bool open, std::string& err) {
    err.clear();
    std::string p = std::to_string(port) + "/tcp";
    std::string out;
    // 优先 firewalld（firewall-cmd 存在时尝试；权限不足/失败则回退 iptables）
    if (runCmd("command -v firewall-cmd", out) && !out.empty()) {
        std::string cmd = open
            ? "firewall-cmd --permanent --add-port=" + p
            : "firewall-cmd --permanent --remove-port=" + p;
        std::string r;
        if (runCmd(cmd, r)) {
            runCmd("firewall-cmd --reload", r);
            return true;
        }
        err = r;  // 记录 firewalld 失败原因，继续尝试 iptables
    }
    // 其次 iptables
    if (runCmd("command -v iptables", out) && !out.empty()) {
        std::string r;
        if (open) {
            // 规则已存在则视为成功
            if (runCmd("iptables -C INPUT -p tcp --dport " + std::to_string(port) + " -j ACCEPT", r))
                return true;
            if (runCmd("iptables -A INPUT -p tcp --dport " + std::to_string(port) + " -j ACCEPT", r))
                return true;
        } else {
            if (runCmd("iptables -D INPUT -p tcp --dport " + std::to_string(port) + " -j ACCEPT", r))
                return true;
        }
        err = r;
        return false;
    }
    if (err.empty())
        err = "未检测到可用的防火墙工具（firewall-cmd / iptables）";
    return false;
}


// 从监听地址串提取端口号
int portOfLocal(const std::string& local) {
    auto pos = local.rfind(":");
    if (pos == std::string::npos) return 0;
    return std::atoi(local.substr(pos + 1).c_str());
}

// 系统防火墙当前实际放行的端口
std::vector<std::string> firewallOpenPorts() {
    std::vector<std::string> result;
    std::string out;
    std::string backend = firewallBackend();
    if (backend == "firewalld") {
        if (runCmd("firewall-cmd --list-ports", out)) {
            std::istringstream iss(out);
            std::string tok;
            while (iss >> tok) result.push_back(tok);
        }
        if (runCmd("firewall-cmd --permanent --list-ports", out)) {
            std::istringstream iss(out);
            std::string tok;
            while (iss >> tok) result.push_back(tok);
        }
    } else if (backend == "iptables") {
        if (runCmd("iptables -S INPUT", out)) {
            std::istringstream iss(out);
            std::string line;
            while (std::getline(iss, line)) {
                if (line.find("-j ACCEPT") == std::string::npos) continue;
                auto pos = line.find("--dport ");
                if (pos == std::string::npos) continue;
                std::string rest = line.substr(pos + 8);
                auto end = rest.find_first_of(" \t");
                std::string p = (end == std::string::npos) ? rest : rest.substr(0, end);
                if (!p.empty()) result.push_back(p + "/tcp");
            }
        }
    } else if (backend == "nftables") {
        if (runCmd("nft list ruleset", out)) {
            std::istringstream iss(out);
            std::string line;
            while (std::getline(iss, line)) {
                if (line.find("accept") == std::string::npos) continue;
                auto pos = line.find("tcp dport ");
                if (pos == std::string::npos) continue;
                std::string rest = line.substr(pos + 10);
                auto end = rest.find_first_of(" \t");
                std::string p = (end == std::string::npos) ? rest : rest.substr(0, end);
                if (!p.empty()) result.push_back(p + "/tcp");
            }
        }
    }
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

// 当前被监听的 TCP 端口及进程
json listeningPorts() {
    json arr = json::array();
    std::string out;
    if (runCmd("ss -tlnp", out) && !out.empty()) {
        std::istringstream iss(out);
        std::string line;
        bool header = true;
        while (std::getline(iss, line)) {
            if (header) { header = false; continue; }
            std::istringstream ls(line);
            std::vector<std::string> c;
            std::string tok;
            while (ls >> tok) c.push_back(tok);
            if (c.size() < 5) continue;
            int port = portOfLocal(c[3]);
            if (port <= 0) continue;
            json j;
            j["local"] = c[3];
            j["port"] = port;
            j["proto"] = "tcp";
            j["process"] = "";
            j["pid"] = 0;
            std::string proc;
            for (size_t i = 5; i < c.size(); ++i) { if (i > 5) proc += " "; proc += c[i]; }
            auto namePos = proc.find("(\"");
            if (namePos != std::string::npos) {
                std::string rest = proc.substr(namePos + 2);
                auto nameEnd = rest.find("\"");
                if (nameEnd != std::string::npos) j["process"] = rest.substr(0, nameEnd);
            }
            auto pidPos = proc.find("pid=");
            if (pidPos != std::string::npos)
                j["pid"] = std::atoi(proc.substr(pidPos + 4).c_str());
            arr.push_back(j);
        }
        if (!arr.empty()) {
            std::sort(arr.begin(), arr.end(), [](const json& a, const json& b) {
                return a.value("port", 0) < b.value("port", 0);
            });
            return arr;
        }
    }
    if (runCmd("netstat -tlnp", out) && !out.empty()) {
        std::istringstream iss(out);
        std::string line;
        bool header = true;
        while (std::getline(iss, line)) {
            if (header) { header = false; continue; }
            std::istringstream ls(line);
            std::vector<std::string> c;
            std::string tok;
            while (ls >> tok) c.push_back(tok);
            if (c.size() < 7) continue;
            if (c[0] != "tcp" && c[0] != "tcp6") continue;
            int port = portOfLocal(c[3]);
            if (port <= 0) continue;
            json j;
            j["local"] = c[3];
            j["port"] = port;
            j["proto"] = "tcp";
            j["process"] = "";
            j["pid"] = 0;
            std::string prog;
            for (size_t i = 6; i < c.size(); ++i) { if (i > 6) prog += " "; prog += c[i]; }
            auto slash = prog.find("/");
            if (slash != std::string::npos) {
                j["pid"] = std::atoi(prog.substr(0, slash).c_str());
                j["process"] = prog.substr(slash + 1);
            }
            arr.push_back(j);
        }
        std::sort(arr.begin(), arr.end(), [](const json& a, const json& b) {
            return a.value("port", 0) < b.value("port", 0);
        });
    }
    return arr;
}
}  // namespace

void NetHandler::registerRoutes(http::Router& router, Guard* guard) {
    router.add("GET", "/api/v1/net/sites",
               [guard](const http::Request& r) { return list(r, guard); });
    router.add("POST", "/api/v1/net/sites",
               [guard](const http::Request& r) { return create(r, guard); });
    router.add("PUT", "/api/v1/net/sites",
               [guard](const http::Request& r) { return update(r, guard); });
    router.add("DELETE", "/api/v1/net/sites",
               [guard](const http::Request& r) { return remove(r, guard); });
    router.add("POST", "/api/v1/net/reload",
               [guard](const http::Request& r) { return status(r, guard); });

    // 系统防火墙端口管理
    router.add("GET", "/api/v1/net/firewall",
               [guard](const http::Request& r) { return fwList(r, guard); });
    router.add("GET", "/api/v1/net/firewall/status",
               [guard](const http::Request& r) { return fwStatus(r, guard); });
    router.add("POST", "/api/v1/net/firewall",
               [guard](const http::Request& r) { return fwOpen(r, guard); });
    router.add("PUT", "/api/v1/net/firewall",
               [guard](const http::Request& r) { return fwToggle(r, guard); });
    router.add("DELETE", "/api/v1/net/firewall",
               [guard](const http::Request& r) { return fwRemove(r, guard); });
}

http::Response NetHandler::list(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor)) return guardErr(403, 403, "仅超管可查看网络配置");

    NetworkRepo repo(*g->conn());
    std::vector<NetworkSite> sites = repo.listAll();
    json arr = json::array();
    for (auto& s : sites) {
        json j;
        fillResponse(j, s);
        arr.push_back(j);
    }
    json out;
    out["code"] = 0;
    out["data"] = arr;
    return http::Response::ok(out.dump());
}

http::Response NetHandler::create(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor)) return guardErr(403, 403, "仅超管可修改网络配置");

    NetworkSite s;
    try {
        json b = json::parse(req.body);
        s.name = b.value("name", "");
        s.type = b.value("type", "api");
        s.bind = b.value("bind", "0.0.0.0");
        s.port = b.value("port", 80);
        s.root_path = b.value("root_path", "");
        s.spa = b.value("spa", 0);
        s.target = b.value("target", "");
        s.enabled = b.value("enabled", 1);
    } catch (...) {
        return guardErr(400, 400, "invalid json");
    }

    std::string err;
    if (!validateSite(s, err)) return guardErr(400, 400, err);

    NetworkRepo repo(*g->conn());
    int64_t id = repo.create(s);
    if (id <= 0) {
        std::string e = repo.err();
        if (e.find("Duplicate") != std::string::npos || e.find("duplicate") != std::string::npos)
            e = "站点名或 地址:端口 已存在";
        return guardErr(409, 409, e);
    }
    json out;
    out["code"] = 0;
    out["message"] = "ok (需重启网关使监听生效)";
    out["data"] = json{{"id", id}};
    return http::Response::ok(out.dump());
}

http::Response NetHandler::update(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor)) return guardErr(403, 403, "仅超管可修改网络配置");

    NetworkSite s;
    try {
        json b = json::parse(req.body);
        s.id = b.value("id", (int64_t)0);
        s.name = b.value("name", "");
        s.type = b.value("type", "api");
        s.bind = b.value("bind", "0.0.0.0");
        s.port = b.value("port", 80);
        s.root_path = b.value("root_path", "");
        s.spa = b.value("spa", 0);
        s.target = b.value("target", "");
        s.enabled = b.value("enabled", 1);
    } catch (...) {
        return guardErr(400, 400, "invalid json");
    }
    if (s.id <= 0) return guardErr(400, 400, "id required");
    std::string err;
    if (!validateSite(s, err)) return guardErr(400, 400, err);

    NetworkRepo repo(*g->conn());
    if (!repo.update(s)) return guardErr(500, 500, "db failed: " + repo.err());

    json out;
    out["code"] = 0;
    out["message"] = "ok (需重启网关使监听生效)";
    return http::Response::ok(out.dump());
}

http::Response NetHandler::remove(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor)) return guardErr(403, 403, "仅超管可修改网络配置");

    std::string idStr = req.queryValue("id");
    if (idStr.empty()) return guardErr(400, 400, "id required");
    int64_t id = std::stoll(idStr);

    NetworkRepo repo(*g->conn());
    auto site = repo.findById(id);
    if (!site) return guardErr(404, 404, "site not found");
    // 保护主站点（不可删除，避免把网络入口弄丢）
    if (site->name == "main") return guardErr(403, 403, "主站点不可删除");
    if (!repo.remove(id)) return guardErr(500, 500, "db failed: " + repo.err());

    json out;
    out["code"] = 0;
    out["message"] = "ok (需重启网关使监听生效)";
    return http::Response::ok(out.dump());
}

http::Response NetHandler::status(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor)) return guardErr(403, 403, "仅超管可操作");

    json out;
    out["code"] = 0;
    out["message"] = "网络配置已保存，请重启 main_server 使新监听生效（systemctl restart main_server）";
    out["data"] = json{{"need_restart", true}};
    return http::Response::ok(out.dump());
}

// ---------- 系统防火墙端口管理 ----------

static std::vector<db::Row> fwRows(Guard* g, std::string& err) {
    std::vector<db::Row> rows;
    std::string sql =
        "SELECT id,port,name,description,enabled,created_at,updated_at "
        "FROM firewall_ports ORDER BY id ASC";
    if (!g->conn()->query(sql, rows)) err = "db query failed";
    return rows;
}

static json fwRowJson(const db::Row& r) {
    json j;
    j["id"] = std::stoll(r.values[0]);
    j["port"] = r.values[1];
    j["name"] = r.values[2];
    j["description"] = r.values[3];
    j["enabled"] = (r.values[4] == "1" || r.values[4] == "true") ? 1 : 0;
    j["created_at"] = r.values.size() > 5 ? r.values[5] : "";
    return j;
}

http::Response NetHandler::fwList(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor)) return guardErr(403, 403, "仅超管可管理网络防火墙");

    std::string err;
    std::vector<db::Row> rows = fwRows(g, err);
    if (rows.empty() && !err.empty()) return guardErr(500, 500, err);

    json arr = json::array();
    for (auto& r : rows) arr.push_back(fwRowJson(r));
    // 按端口数值升序
    std::sort(arr.begin(), arr.end(), [](const json& a, const json& b) {
        return std::stoi(a.value("port", "0")) < std::stoi(b.value("port", "0"));
    });

    json out;
    out["code"] = 0;
    out["message"] = "ok";
    out["data"] = json{{"backend", firewallBackend()}, {"ports", arr}, {"open_ports", firewallOpenPorts()}, {"listening", listeningPorts()}};
    return http::Response::ok(out.dump());
}

http::Response NetHandler::fwStatus(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor)) return guardErr(403, 403, "仅超管可管理网络防火墙");

    json out;
    out["code"] = 0;
    out["message"] = "ok";
    out["data"] = json{{"backend", firewallBackend()},
                       {"hint", "子服务在自身配置中绑定端口后，在此开启对应端口即可对外放行。"}};
    return http::Response::ok(out.dump());
}

http::Response NetHandler::fwOpen(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor)) return guardErr(403, 403, "仅超管可管理网络防火墙");

    json b;
    try { b = json::parse(req.body); } catch (...) { return guardErr(400, 400, "invalid json"); }
    int port = b.value("port", 0);
    std::string name = str::trim(b.value("name", ""));
    std::string desc = b.value("description", "");
    if (port <= 0 || port > 65535) return guardErr(400, 400, "端口号需在 1~65535 之间");
    if (name.empty()) name = "端口 " + std::to_string(port);
    if (name.size() > 64) return guardErr(400, 400, "名称过长（<=64）");

    // 重复端口：已存在则返回 409
    std::vector<db::Row> rows;
    std::string sql = "SELECT id FROM firewall_ports WHERE port='" +
                      db::escape(g->conn()->raw(), std::to_string(port)) + "' LIMIT 1";
    if (g->conn()->query(sql, rows) && !rows.empty())
        return guardErr(409, 409, "该端口已在列表中");

    // 先在系统防火墙放行（失败仍允许记录，但把失败信息带回前端）
    std::string fwErr;
    bool fwOk = applyFirewall(port, true, fwErr);

    std::string ins = "INSERT INTO firewall_ports (port,name,description,enabled) VALUES ('" +
                      db::escape(g->conn()->raw(), std::to_string(port)) + "','" +
                      db::escape(g->conn()->raw(), name) + "','" +
                      db::escape(g->conn()->raw(), desc) + "'," +
                      (fwOk ? "1" : "0") + ")";
    if (g->conn()->exec(ins) < 0) return guardErr(500, 500, "db insert failed");

    json out;
    out["code"] = 0;
    out["message"] = fwOk ? "已在系统防火墙放行端口 " + std::to_string(port)
                          : "已记录端口，但防火墙命令执行失败：" + fwErr;
    out["data"] = json{{"firewall_ok", fwOk}, {"backend", firewallBackend()}};
    return http::Response::ok(out.dump());
}

http::Response NetHandler::fwToggle(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor)) return guardErr(403, 403, "仅超管可管理网络防火墙");

    json b;
    try { b = json::parse(req.body); } catch (...) { return guardErr(400, 400, "invalid json"); }
    int64_t id = b.value("id", (int64_t)0);
    int enabled = b.value("enabled", 1) ? 1 : 0;

    std::vector<db::Row> rows;
    std::string sql = "SELECT id,port FROM firewall_ports WHERE id=" + std::to_string(id) + " LIMIT 1";
    if (!g->conn()->query(sql, rows) || rows.empty())
        return guardErr(404, 404, "端口记录不存在");
    int port = std::atoi(rows[0].values[1].c_str());

    std::string fwErr;
    bool fwOk = applyFirewall(port, enabled != 0, fwErr);

    std::string upd = "UPDATE firewall_ports SET enabled=" + std::to_string(enabled) +
                      " WHERE id=" + std::to_string(id);
    if (g->conn()->exec(upd) < 0) return guardErr(500, 500, "db update failed");

    json out;
    out["code"] = 0;
    out["message"] = fwOk ? (enabled ? "端口已放行" : "端口已关闭")
                          : "状态已保存，但防火墙命令执行失败：" + fwErr;
    out["data"] = json{{"firewall_ok", fwOk}, {"backend", firewallBackend()}};
    return http::Response::ok(out.dump());
}

http::Response NetHandler::fwRemove(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");
    if (!g->isSuperAdmin(actor)) return guardErr(403, 403, "仅超管可管理网络防火墙");

    std::string idStr = req.queryValue("id");
    if (idStr.empty()) return guardErr(400, 400, "id required");
    int64_t id = std::stoll(idStr);

    std::vector<db::Row> rows;
    std::string sql = "SELECT id,port FROM firewall_ports WHERE id=" + std::to_string(id) + " LIMIT 1";
    if (!g->conn()->query(sql, rows) || rows.empty())
        return guardErr(404, 404, "端口记录不存在");
    int port = std::atoi(rows[0].values[1].c_str());

    std::string fwErr;
    bool fwOk = applyFirewall(port, false, fwErr);

    std::string del = "DELETE FROM firewall_ports WHERE id=" + std::to_string(id);
    if (g->conn()->exec(del) < 0) return guardErr(500, 500, "db delete failed");

    json out;
    out["code"] = 0;
    out["message"] = fwOk ? "已删除并关闭端口 " + std::to_string(port)
                          : "已删除记录，但关闭防火墙失败：" + fwErr;
    out["data"] = json{{"firewall_ok", fwOk}, {"backend", firewallBackend()}};
    return http::Response::ok(out.dump());
}

}  // namespace evwang