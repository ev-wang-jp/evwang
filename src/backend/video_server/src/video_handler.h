#ifndef EVWANG_VIDEO_HANDLER_H
#define EVWANG_VIDEO_HANDLER_H

#include "http/router.h"
#include "auth/jwt.h"

namespace evwang {

class VideoHandler {
public:
    static void init(auth::Jwt* jwt, const std::string& videosRoot);
    static void registerRoutes(http::Router& router);
};

}  // namespace evwang

#endif  // EVWANG_VIDEO_HANDLER_H