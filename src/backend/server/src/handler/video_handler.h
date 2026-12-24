#ifndef EVWANG_VIDEO_HANDLER_H
#define EVWANG_VIDEO_HANDLER_H

#include "http/router.h"

namespace evwang {

class Guard;

class VideoHandler {
public:
    static void registerRoutes(http::Router& router, Guard* guard);
};

}  // namespace evwang

#endif  // EVWANG_VIDEO_HANDLER_H