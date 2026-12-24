#include "handler/file_handler.h"

#include <algorithm>
#include <cerrno>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>
#include <vector>

#include <nlohmann/json.hpp>

#include "util/log.h"
#include "util/string.h"

using json = nlohmann::json;

namespace evwang {

namespace fs = std::filesystem;

namespace {

std::string fsRoot(const Config& cfg) { return cfg.data_root + "/res/files"; }

// 规范化访问路径：去掉首尾斜杠、合并多余斜杠、拒绝 ".." 逃逸。
// 返回去掉前导 '/' 后的相对路径；非法返回 false。
bool normRel(const std::string& path, std::string& out) {
    std::vector<std::string> segs;
    std::string cur;
    for (char c : path) {
        if (c == '/') {
            if (!cur.empty()) { segs.push_back(cur); cur.clear(); }
        } else {
            cur.push_back(c);
        }
    }
    if (!cur.empty()) segs.push_back(cur);
    for (auto& s : segs) {
        if (s == "." ) continue;
        if (s == "..") return false;  // 禁止目录穿越
    }
    std::string rel;
    for (size_t i = 0; i < segs.size(); ++i) {
        if (i) rel += "/";
        rel += segs[i];
    }
    out = rel;
    return true;
}

// 校验 actor 对 rel 路径的访问权限。rel 允许为 ""（根）。
bool allow(const Actor& a, const std::string& rel) {
    if (a.global_role == "super_admin") return true;
    // 普通用户：只能进入共享区 /shared/ 与本账号个人区 /u/<account>/
    if (rel == "shared") return a.affiliation == "internal";
    if (str::startsWith(rel, "shared/")) return a.affiliation == "internal";
    if (rel == "u/" + a.account) return true;
    return str::startsWith(rel, "u/" + a.account + "/");
}

// 增删改（上传/新建/重命名/删除）仅等级 ≥4 或超管可用
bool canWrite(const Actor& a) {
    if (a.global_role == "super_admin") return true;
    return a.main_level >= 4;
}

// rel -> 绝对路径（在 fsRoot 内）。越权/逃逸返回 false。
bool resolvePath(const Config& cfg, const Actor& a, const std::string& path,
                 fs::path& out, std::string& rel) {
    if (!normRel(path, rel)) return false;
    if (!allow(a, rel)) return false;
    fs::path base = fsRoot(cfg);
    fs::path target = base;
    if (!rel.empty()) target = base / fs::path(rel);
    // 防御：规范化后必须仍在根内（拦截符号链接逃逸）
    std::error_code ec;
    auto canon = fs::weakly_canonical(target, ec);
    if (ec) return false;
    auto cbase = fs::weakly_canonical(base, ec);
    if (ec) return false;
    if (canon.string().size() < cbase.string().size() ||
        canon.string().compare(0, cbase.string().size(), cbase.string()) != 0)
        return false;
    out = canon;
    return true;
}

int64_t mtimeMs(const fs::directory_entry& de) {
    std::error_code ec;
    auto t = de.last_write_time(ec);
    if (ec) return 0;
    using namespace std::chrono;
    // file_time 的 epoch 与 system_clock 不一致：用「此刻两侧时间点对齐」换算成 Unix 毫秒
    auto offset = fs::file_time_type::clock::now().time_since_epoch() -
                  system_clock::now().time_since_epoch();
    return duration_cast<milliseconds>(t.time_since_epoch() - offset).count();
}

std::string queryS(const http::Request& req, const char* key) {
    return str::trim(req.queryValue(key));
}

}  // namespace

void FileHandler::registerRoutes(http::Router& router, Guard* guard) {
    router.add("GET", "/api/v1/fs/tree",
               [guard](const http::Request& r) { return listDir(r, guard); });
    router.add("POST", "/api/v1/fs/mkdir",
               [guard](const http::Request& r) { return makeDir(r, guard); });
    router.add("POST", "/api/v1/fs/upload",
               [guard](const http::Request& r) { return upload(r, guard); });
    router.add("GET", "/api/v1/fs/download",
               [guard](const http::Request& r) { return download(r, guard); });
    router.add("DELETE", "/api/v1/fs/delete",
               [guard](const http::Request& r) { return del(r, guard); });
    router.add("POST", "/api/v1/fs/rename",
               [guard](const http::Request& r) { return rename(r, guard); });
}

http::Response FileHandler::listDir(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");

    std::string scope = queryS(req, "scope");
    std::string rel, path = queryS(req, "path");
    fs::path dir;

    // 系统数据视图：仅超管可浏览真实 data_root（config/web/*.tbl/apps 等），只读
    bool sysScope = (scope == "sys");
    if (sysScope) {
        if (actor.global_role != "super_admin")
            return guardErr(403, 403, "仅超管可浏览系统数据目录");
        std::string rel2;
        if (!normRel(path, rel2)) return guardErr(400, 400, "路径非法");
        fs::path base = fs::path(g->cfg()->data_root);
        fs::path target = base;
        if (!rel2.empty()) target = base / fs::path(rel2);
        std::error_code ec;
        auto canon = fs::weakly_canonical(target, ec);
        if (ec) return guardErr(403, 403, "路径非法");
        auto cbase = fs::weakly_canonical(base, ec);
        if (ec || canon.string().compare(0, cbase.string().size(), cbase.string()) != 0)
            return guardErr(403, 403, "路径越界");
        dir = canon;
        rel = rel2;
    } else {
        if (!resolvePath(*g->cfg(), actor, path, dir, rel))
            return guardErr(403, 403, "无权访问该目录或路径非法");
    }

    std::error_code ec;
    if (!fs::exists(dir, ec)) {
        if (sysScope) return guardErr(404, 404, "目录不存在");
        // 自动创建目录链（个人区 /u/<account> 首次访问时自动落盘）
        fs::create_directories(dir, ec);
        if (!ec && !fs::is_directory(dir, ec)) ec = std::make_error_code(std::errc::not_a_directory);
    }
    if (ec) return guardErr(500, 500, "访问目录失败");
    if (!fs::is_directory(dir, ec)) return guardErr(400, 400, "路径不是目录");

    json arr = json::array();
    for (const auto& de : fs::directory_iterator(dir, fs::directory_options::skip_permission_denied, ec)) {
        if (ec) break;
        json e;
        e["name"] = de.path().filename().string();
        e["dir"] = de.is_directory(ec);
        e["size"] = e["dir"] ? 0 : (de.is_regular_file(ec) ? (int64_t)de.file_size(ec) : 0);
        e["mtime"] = mtimeMs(de);
        arr.push_back(std::move(e));
    }
    // 目录优先，再按名称排序
    std::stable_sort(arr.begin(), arr.end(), [](const json& a, const json& b) {
        if (a["dir"] != b["dir"]) return a["dir"] == true;
        return a["name"] < b["name"];
    });

    json j;
    j["code"] = 0; j["message"] = "ok";
    j["data"] = json{{"path", "/" + rel}, {"owner", actor.account},
                     {"admin", actor.global_role == "super_admin"},
                     {"sysScope", sysScope},
                     {"write", sysScope ? false : canWrite(actor)},
                     {"entries", std::move(arr)}};
    return http::Response::ok(j.dump());
}

http::Response FileHandler::makeDir(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");

    std::string rel, path = queryS(req, "path");
    fs::path parent;
    if (!resolvePath(*g->cfg(), actor, path, parent, rel))
        return guardErr(403, 403, "无权访问该目录或路径非法");
    if (!canWrite(actor)) return guardErr(403, 403, "仅等级4及以上可新建目录");

    std::string name = queryS(req, "name");
    if (name.empty() || name == "." || name == ".." ||
        name.find('/') != std::string::npos)
        return guardErr(400, 400, "目录名非法");

    std::error_code ec;
    if (!fs::is_directory(parent, ec)) return guardErr(400, 400, "父目录不存在");
    fs::create_directory(parent / name, ec);
    if (ec) return guardErr(500, 500, "创建失败: " + std::string(std::strerror(ec.value())));
    log::info("fs mkdir: " + (parent / name).string() + " by " + actor.account);
    json j; j["code"] = 0; j["message"] = "ok";
    return http::Response::ok(j.dump());
}

http::Response FileHandler::upload(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");

    std::string rel, path = queryS(req, "path");
    fs::path dir;
    if (!resolvePath(*g->cfg(), actor, path, dir, rel))
        return guardErr(403, 403, "无权上传到该目录或路径非法");
    if (!canWrite(actor)) return guardErr(403, 403, "仅等级4及以上可上传");

    std::string filename = queryS(req, "filename");
    if (filename.empty()) return guardErr(400, 400, "filename required");
    // 仅取文件名段，丢弃可能的路径
    filename = fs::path(filename).filename().string();
    if (filename.empty() || filename == "." || filename == "..")
        return guardErr(400, 400, "文件名非法");
    if (req.body.empty()) return guardErr(400, 400, "文件内容为空");

    std::error_code ec;
    if (!fs::is_directory(dir, ec)) {
        // 目录链不存在则自动创建（个人区首次上传）
        fs::create_directories(dir, ec);
        if (!ec && !fs::is_directory(dir, ec)) ec = std::make_error_code(std::errc::not_a_directory);
    }
    if (ec) return guardErr(500, 500, "目标目录不可用");
    fs::path dest = dir / filename;

    {
        std::ofstream out(dest, std::ios::binary | std::ios::trunc);
        out.write(req.body.data(), (std::streamsize)req.body.size());
        if (!out) return guardErr(500, 500, "写入失败: " + std::string(std::strerror(errno)));
    }
    log::info("fs upload: " + dest.string() + " (" + std::to_string(req.body.size()) +
              "B) by " + actor.account);
    json j; j["code"] = 0; j["message"] = "ok";
    j["data"] = json{{"size", (int64_t)req.body.size()}};
    return http::Response::ok(j.dump());
}

http::Response FileHandler::download(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");

    std::string rel, path = queryS(req, "path");
    fs::path src;
    if (!resolvePath(*g->cfg(), actor, path, src, rel))
        return guardErr(403, 403, "无权下载该文件或路径非法");

    std::error_code ec;
    if (!fs::is_regular_file(src, ec)) return guardErr(404, 404, "文件不存在");

    std::ifstream in(src, std::ios::binary);
    if (!in) return guardErr(404, 404, "文件不可读");
    std::stringstream ss;
    ss << in.rdbuf();

    http::Response resp;
    resp.status = 200;
    resp.content_type = "application/octet-stream";
    resp.body = ss.str();
    std::string fname = src.filename().string();
    resp.setHeader("Content-Disposition", "attachment; filename=\"" + fname + "\"");
    return resp;
}

http::Response FileHandler::del(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");

    std::string rel, path = queryS(req, "path");
    fs::path target;
    if (!resolvePath(*g->cfg(), actor, path, target, rel))
        return guardErr(403, 403, "无权删除该路径或路径非法");
    if (!canWrite(actor)) return guardErr(403, 403, "仅等级4及以上可删除");

    std::error_code ec;
    if (!fs::exists(target, ec)) return guardErr(404, 404, "路径不存在");
    if (rel.empty()) return guardErr(400, 400, "不能删除根目录");

    fs::remove_all(target, ec);
    if (ec) return guardErr(500, 500, "删除失败: " + std::string(std::strerror(ec.value())));
    log::info("fs delete: " + target.string() + " by " + actor.account);
    json j; j["code"] = 0; j["message"] = "ok";
    return http::Response::ok(j.dump());
}

http::Response FileHandler::rename(const http::Request& req, Guard* g) {
    Actor actor;
    if (!g->resolve(req, actor)) return guardErr(401, 401, "unauthorized");

    std::string rel, path = queryS(req, "path");
    fs::path target;
    if (!resolvePath(*g->cfg(), actor, path, target, rel))
        return guardErr(403, 403, "无权重命名该路径或路径非法");
    if (!canWrite(actor)) return guardErr(403, 403, "仅等级4及以上可重命名");

    std::string newName = queryS(req, "new_name");
    if (newName.empty() || newName == "." || newName == ".." ||
        newName.find('/') != std::string::npos)
        return guardErr(400, 400, "名称非法");

    std::error_code ec;
    if (!fs::exists(target, ec)) return guardErr(404, 404, "路径不存在");
    fs::path dest = target.parent_path() / newName;
    fs::rename(target, dest, ec);
    if (ec) return guardErr(500, 500, "重命名失败: " + std::string(std::strerror(ec.value())));
    json j; j["code"] = 0; j["message"] = "ok";
    return http::Response::ok(j.dump());
}

}  // namespace evwang