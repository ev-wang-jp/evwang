#ifndef EVWANG_CHESS_HANDLER_H
#define EVWANG_CHESS_HANDLER_H

#include "http/router.h"

namespace evwang {

class Guard;

class ChessHandler {
public:
    static void registerRoutes(http::Router& router, Guard* guard);
};

}  // namespace evwang

#endif  // EVWANG_CHESS_HANDLER_H