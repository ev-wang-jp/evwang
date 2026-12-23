#ifndef EVWANG_STOCK_HANDLER_H
#define EVWANG_STOCK_HANDLER_H

#include "auth/jwt.h"
#include "http/router.h"

namespace evwang {

class StockHandler {
public:
    static void init(auth::Jwt* jwt);

    static void registerRoutes(http::Router& router);

    static http::Response stockQuote(const http::Request& req);
    static http::Response stockList(const http::Request& req);
    static http::Response ping(const http::Request& req);
};

}  // namespace evwang

#endif  // EVWANG_STOCK_HANDLER_H