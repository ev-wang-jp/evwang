#include "http/router.h"

#include <cstdlib>
#include <map>

#include "http/static_file.h"
#include "net/http_client.h"
#include "util/string.h"

namespace evwang::http {

void Router::add(const std::string& method, const std::string& prefix, Handler h) {
    routes_.push_back(Route{method, prefix, std::move(h)});
}

bool Router::dispatch(const Request& req, Response& res) const {
    // 反向代理站点：流式转发到目标（自研 nginx 的 proxy_pass）。
    // 采用响应头回调 + 实体分块回调，把上游状态行/内容类型/头部原样透传，
    // 实体按到达分段实时写回，避免整包缓冲（大文件/SSE 友好）。
    if (!proxy_target_.empty() && proxy_target_ != "-") {
        res.stream = true;
        res.manual_head = true;  // 状态行/头部由 stream_fn 透传上游
        const std::string target = proxy_target_;
        const std::string reqPath = req.path;
        const std::string method = req.method;
        const std::string reqBody = req.body;
        const auto reqHeaders = req.headers;  // 复制当前请求头供 stream_fn 使用
        res.stream_fn = [target, reqPath, method, reqBody, reqHeaders](
                            http::StreamWriter& w) {
            std::vector<net::Header> hdrs;
            for (auto& kv : reqHeaders) {
                if (kv.first == "host") continue;        // Host 由目标接管
                if (kv.first == "content-length") continue;  // 长度由 body 决定
                hdrs.emplace_back(kv.first, kv.second);
            }
            if (!reqBody.empty())
                hdrs.emplace_back("Content-Length", std::to_string(reqBody.size()));

            std::string url = target + reqPath;
            bool headOk = false;
            net::HttpResp up = net::httpRequestStream(
                method, url, hdrs, reqBody,
                // onHead：先把上游状态行 + 头部转给客户端
                [&](long status, const std::map<std::string, std::string>& hdrs) {
                    std::string head = "HTTP/1.1 " + std::to_string(status) +
                                       " Proxy\r\n";
                    for (const auto& kv : hdrs) {
                        // 传输编码/长度改写为 chunked，交由本层分块；连接交给本层管理
                        if (kv.first == "transfer-encoding") continue;
                        if (kv.first == "content-length") continue;
                        if (kv.first == "connection") continue;
                        head += kv.first + ": " + kv.second + "\r\n";
                    }
                    head += "Transfer-Encoding: chunked\r\n\r\n";
                    headOk = w.writeHeadRaw(head);
                    return headOk;
                },
                // onData：把上游实体分段原样写回（write 自动加 chunk 帧）
                [&](const char* d, size_t n) {
                    if (!headOk) return false;
                    return w.write(std::string(d, n));
                },
                60000,
                true /* noBuffer: 纯转发不累积 */);
            w.end();
            if (!headOk) {
                // 客户端头尚未写出：回 502 空响应（无法补全头部，直接断开）
                return;
            }
            (void)up;
        };
        return true;
    }

    if (middleware_) {
        Response mw = middleware_(req);
        if (mw.body.empty() == false || mw.status != 200) {
            // 中间件短路：通常返回错误时 body 非空；空 body 且 200 视为放行
            if (mw.status >= 400) {
                res = mw;
                return true;
            }
        }
    }
    const Route* best = nullptr;
    for (const auto& r : routes_) {
        if (r.method != req.method) continue;
        if (!str::startsWith(req.pathOnly, r.prefix)) continue;
        // 前缀匹配：选择「最长/最具体」的路由，避免 /projects 抢占 /projects/members
        if (!best || r.prefix.size() > best->prefix.size()) best = &r;
    }
    if (best) {
        res = best->handler(req);
        return true;
    }
    // 后端作为统一网络入口：非 API 请求由静态文件服务接管（替代 nginx 静态站点）
    if (req.method == "GET" || req.method == "HEAD") {
        if (!static_root_.empty()) {
            if (serveStaticFile(static_root_, req.pathOnly, spa_, res)) {
                if (req.method == "HEAD") res.body.clear();
                return true;
            }
        }
    }
    res = Response::notFound(
        R"({"code":404,"message":"not found","data":null})");
    return true;
}

}  // namespace evwang::http