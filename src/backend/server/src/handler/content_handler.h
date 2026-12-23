#ifndef EVWANG_CONTENT_HANDLER_H
#define EVWANG_CONTENT_HANDLER_H

#include "http/router.h"
#include "util/guard.h"

namespace evwang {

// 站点内容：主页产品展示、三方服务（公开读取 + 内部管理）
class ContentHandler {
public:
    static void registerRoutes(http::Router& router, Guard* guard);

    // 公开读取
    static http::Response listShowcases(const http::Request& req, Guard* g);
    static http::Response showcaseFile(const http::Request& req, Guard* g);  // 图片 / 附件
    static http::Response listThirdServices(const http::Request& req, Guard* g);
    static http::Response contactInfo(const http::Request& req, Guard* g);   // QQ 群号等

    // 内部管理（经理 4 级以上）
    static http::Response manageList(const http::Request& req, Guard* g);    // 含未启用
    static http::Response manageThirds(const http::Request& req, Guard* g);  // 三方服务含未启用
    static http::Response createShowcase(const http::Request& req, Guard* g);
    static http::Response updateShowcase(const http::Request& req, Guard* g);
    static http::Response deleteShowcase(const http::Request& req, Guard* g);
    static http::Response uploadImage(const http::Request& req, Guard* g);
    static http::Response deleteImage(const http::Request& req, Guard* g);
    static http::Response createThird(const http::Request& req, Guard* g);
    static http::Response updateThird(const http::Request& req, Guard* g);
    static http::Response deleteThird(const http::Request& req, Guard* g);
};

}  // namespace evwang

#endif  // EVWANG_CONTENT_HANDLER_H