#include "stock_handler.h"

#include <ctime>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "db/engine.h"
#include "net/http_client.h"
#include "util/log.h"
#include "util/string.h"

using json = nlohmann::json;

namespace evwang {

namespace {
auth::Jwt* g_jwt = nullptr;

http::Response errJson(int status, int code, const std::string& msg) {
    json j;
    j["code"] = code;
    j["message"] = msg;
    j["data"] = nullptr;
    return http::Response::json(status, j.dump());
}

http::Response okJson(const json& data) {
    json j;
    j["code"] = 0;
    j["message"] = "ok";
    j["data"] = data;
    return http::Response::ok(j.dump());
}

void ensureSchema() {
    auto& eng = db::Engine::instance();

    auto mkcol = [](const std::string& n, const std::string& d, bool hd, bool ai) {
        db::ColumnDef c; c.name = n; c.default_ = d; c.has_default = hd;
        c.auto_incr = ai; c.not_null = true; return c;
    };
    auto createIf = [&](const std::string& name,
                        std::vector<std::function<db::ColumnDef()>> defs,
                        std::vector<std::vector<std::string>> uks) {
        if (eng.hasTable(name)) return;
        std::vector<db::ColumnDef> cols;
        for (auto& f : defs) cols.push_back(f());
        eng.createTable(name, cols, uks);
        eng.persist(name);
    };

    // 股票基础信息：代码/名称/市场/行业
    createIf("stk_symbols", {
        [&]{ return mkcol("id","",false,true); },
        [&]{ return mkcol("code","",false,false); },
        [&]{ return mkcol("name","",false,false); },
        [&]{ return mkcol("market","",false,false); },
        [&]{ return mkcol("industry","",true,false); },
        [&]{ return mkcol("enabled","1",true,false); },
        [&]{ return mkcol("created_at","",true,false); },
    }, {{"code"}});

    // 实时行情快照：定时抓取落盘
    createIf("stk_quotes", {
        [&]{ return mkcol("id","",false,true); },
        [&]{ return mkcol("code","",false,false); },
        [&]{ return mkcol("ts","",false,false); },
        [&]{ return mkcol("open","0",true,false); },
        [&]{ return mkcol("high","0",true,false); },
        [&]{ return mkcol("low","0",true,false); },
        [&]{ return mkcol("close","0",true,false); },
        [&]{ return mkcol("prev_close","0",true,false); },
        [&]{ return mkcol("volume","0",true,false); },
        [&]{ return mkcol("amount","0",true,false); },
    }, {{"code","ts"}});

    // K线聚合：1m/5m/15m/30m/60m/D/W/M
    createIf("stk_klines", {
        [&]{ return mkcol("id","",false,true); },
        [&]{ return mkcol("code","",false,false); },
        [&]{ return mkcol("period","",false,false); },
        [&]{ return mkcol("ts","",false,false); },
        [&]{ return mkcol("open","0",true,false); },
        [&]{ return mkcol("high","0",true,false); },
        [&]{ return mkcol("low","0",true,false); },
        [&]{ return mkcol("close","0",true,false); },
        [&]{ return mkcol("volume","0",true,false); },
        [&]{ return mkcol("amount","0",true,false); },
    }, {{"code","period","ts"}});

    // 量化策略定义
    createIf("stk_strategies", {
        [&]{ return mkcol("id","",false,true); },
        [&]{ return mkcol("user_id","",false,false); },
        [&]{ return mkcol("name","",false,false); },
        [&]{ return mkcol("kind","",false,false); },
        [&]{ return mkcol("params","",true,false); },
        [&]{ return mkcol("status","draft",true,false); },
        [&]{ return mkcol("created_at","",true,false); },
    }, {});

    // 持仓
    createIf("stk_positions", {
        [&]{ return mkcol("id","",false,true); },
        [&]{ return mkcol("user_id","",false,false); },
        [&]{ return mkcol("strategy_id","0",true,false); },
        [&]{ return mkcol("code","",false,false); },
        [&]{ return mkcol("quantity","0",true,false); },
        [&]{ return mkcol("cost_price","0",true,false); },
        [&]{ return mkcol("updated_at","",true,false); },
    }, {{"user_id","strategy_id","code"}});

    // 交易记录
    createIf("stk_trades", {
        [&]{ return mkcol("id","",false,true); },
        [&]{ return mkcol("user_id","",false,false); },
        [&]{ return mkcol("strategy_id","0",true,false); },
        [&]{ return mkcol("code","",false,false); },
        [&]{ return mkcol("side","",false,false); },
        [&]{ return mkcol("quantity","0",true,false); },
        [&]{ return mkcol("price","0",true,false); },
        [&]{ return mkcol("amount","0",true,false); },
        [&]{ return mkcol("ts","",false,false); },
    }, {});
}

}  // namespace

void StockHandler::init(auth::Jwt* jwt) {
    g_jwt = jwt;
    ensureSchema();
}

void StockHandler::registerRoutes(http::Router& router) {
    router.add("GET", "/api/v1/assistant/stock/quote",
               [](const http::Request& req) { return stockQuote(req); });
    router.add("GET", "/api/v1/assistant/stock/list",
               [](const http::Request& req) { return stockList(req); });
    router.add("GET", "/api/v1/stock/ping",
               [](const http::Request& req) { return ping(req); });
}

http::Response StockHandler::stockQuote(const http::Request& req) {
    const std::string list = req.queryValue("list");
    if (list.empty()) return errJson(400, 400, "list required");

    const std::string upUrl = "http://hq.sinajs.cn/list=" + list;
    std::vector<net::Header> headers;
    headers.emplace_back("Referer", "https://finance.sina.com.cn/");
    headers.emplace_back("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64)");
    net::HttpResp up = net::httpRequest("GET", upUrl, headers, "", nullptr, 15000);
    if (!up.ok) return errJson(502, 502, "upstream error: " + up.error);

    http::Response r;
    r.status = (up.status == 0) ? 502 : (int)up.status;
    r.content_type = "text/plain; charset=gbk";
    r.body = up.body;
    return r;
}

http::Response StockHandler::stockList(const http::Request& req) {
    const std::string node = req.queryValue("node");
    const std::string page = req.queryValue("page");
    if (node.empty() || page.empty()) return errJson(400, 400, "node/page required");

    const std::string upUrl =
        "https://vip.stock.finance.sina.com.cn/quotes_service/api/json_v2.php/"
        "Market_Center.getHQNodeData?page=" + page +
        "&num=100&sort=changepercent&asc=0&node=" + node +
        "&symbol=&_s_r_a=init";
    std::vector<net::Header> headers;
    headers.emplace_back("Referer", "https://finance.sina.com.cn/");
    headers.emplace_back("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64)");
    net::HttpResp up = net::httpRequest("GET", upUrl, headers, "", nullptr, 15000);
    if (!up.ok) return errJson(502, 502, "upstream error: " + up.error);

    http::Response r;
    r.status = (up.status == 0) ? 502 : (int)up.status;
    r.content_type = "application/json; charset=utf-8";
    r.body = up.body;
    return r;
}

http::Response StockHandler::ping(const http::Request& req) {
    (void)req;
    json data;
    data["service"] = "stock";
    data["status"] = "ok";
    data["time"] = static_cast<long long>(std::time(nullptr));
    return okJson(data);
}

}  // namespace evwang