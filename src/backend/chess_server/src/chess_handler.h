#ifndef EVWANG_CHESS_HANDLER_H
#define EVWANG_CHESS_HANDLER_H

#include "http/router.h"
#include "auth/jwt.h"

namespace evwang {

class ChessHandler {
public:
    static void init(auth::Jwt* jwt);
    static void registerRoutes(http::Router& router);
};

}  // namespace evwang

#endif  // EVWANG_CHESS_HANDLER_H