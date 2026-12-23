#ifndef EVWANG_HTTP_ROUTER_H
#define EVWANG_HTTP_ROUTER_H

#include <functional>
#include <string>
#include <vector>

#include "http/request.h"
#include "http/response.h"

namespace evwang::http {

using Handler = std::function<Response(const Request&)>;

// 简单路由：精确匹配 method + 前缀路径；/api/v1 统一前缀由注册处给定
struct Route {
    std::string method;
    std::string prefix;
    Handler handler;
};

class Router {
public:
    void add(const std::string& method, const std::string& prefix, Handler h);

    // 可选：全局前置中间件（鉴权等）：返回非 null 表示直接返回
    using Middleware = std::function<Response(const Request&)>;
    void setMiddleware(Middleware mw) { middleware_ = mw; }

    // 静态资源根目录：设置后，非 /api 前缀的 GET 请求直接由静态文件服务处理
    // （前端单页应用托管，替代 nginx 的静态站点）。asSpa=true 时 history 路由回退 index.html。
    void setStaticRoot(const std::string& root, bool asSpa = true) {
        static_root_ = root;
        spa_ = asSpa;
    }
    const std::string& staticRoot() const { return static_root_; }

    // 反代目标端口模式：设置后所有请求原样转发到 target（如 http://127.0.0.1:3000）。
    // 该端口只作反代，不提供业务 API / 静态托管。用于"站点代理"型监听。
    void setProxyTarget(const std::string& target) { proxy_target_ = target; }
    const std::string& proxyTarget() const { return proxy_target_; }

    // 返回 true 表示已处理，res 为结果
    bool dispatch(const Request& req, Response& res) const;

private:
    std::vector<Route> routes_;
    Middleware middleware_;
    std::string static_root_;
    bool spa_ = true;
    std::string proxy_target_;
};

}  // namespace evwang::http

#endif  // EVWANG_HTTP_ROUTER_H