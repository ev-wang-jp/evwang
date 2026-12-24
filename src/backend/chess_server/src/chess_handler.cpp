#include "chess_handler.h"
#include "util/log.h"
#include <nlohmann/json.hpp>
#include <map>
#include <mutex>
#include <random>

using json = nlohmann::json;

namespace evwang {

namespace {

auth::Jwt* g_jwt = nullptr;

struct ChessGame {
    int board[15][15] = {};
    int turn = 1;
    int winner = 0;
    int moveCount = 0;
    std::string sessionId;
    int playerId = 0;
};

std::mutex g_gamesMutex;
std::map<std::string, ChessGame> g_games;

std::string makeSessionId() {
    static std::random_device rd;
    static std::mt19937 gen(rd());
    std::uniform_int_distribution<int> dist(100000, 999999);
    return "game_" + std::to_string(dist(gen));
}

bool checkWin(ChessGame& g, int player, int row, int col) {
    const int dirs[4][2] = {{0,1}, {1,0}, {1,1}, {1,-1}};
    for (auto& d : dirs) {
        int count = 1;
        for (int i = 1; i < 5; i++) {
            int r = row + d[0]*i, c = col + d[1]*i;
            if (r < 0 || r >= 15 || c < 0 || c >= 15 || g.board[r][c] != player) break;
            count++;
        }
        for (int i = 1; i < 5; i++) {
            int r = row - d[0]*i, c = col - d[1]*i;
            if (r < 0 || r >= 15 || c < 0 || c >= 15 || g.board[r][c] != player) break;
            count++;
        }
        if (count >= 5) return true;
    }
    return false;
}

std::pair<int,int> aiMove(ChessGame& g) {
    int bestScore = -1, bestR = 7, bestC = 7;
    for (int r = 0; r < 15; r++) {
        for (int c = 0; c < 15; c++) {
            if (g.board[r][c] != 0) continue;
            int score = 0;
            for (int dr = -2; dr <= 2; dr++) {
                for (int dc = -2; dc <= 2; dc++) {
                    int nr = r+dr, nc = c+dc;
                    if (nr<0||nr>=15||nc<0||nc>=15) continue;
                    if (g.board[nr][nc] == 2) score += 10;
                    if (g.board[nr][nc] == 1) score += 8;
                }
            }
            if (score > bestScore) { bestScore = score; bestR = r; bestC = c; }
        }
    }
    return {bestR, bestC};
}

int authenticateUser(const http::Request& req) {
    if (!g_jwt) return 0;
    auto authIt = req.headers.find("authorization");
    if (authIt == req.headers.end()) return -1;
    std::string token = authIt->second;
    if (token.substr(0, 7) == "Bearer ") token = token.substr(7);
    auto claims = g_jwt->parse(token);
    if (!claims.valid) return -1;
    try { return std::stoi(claims.sub); } catch (...) { return -1; }
}

json boardToJson(ChessGame& g) {
    json boardArr = json::array();
    for (int r = 0; r < 15; r++) {
        json rowArr = json::array();
        for (int c = 0; c < 15; c++) {
            rowArr.push_back(g.board[r][c]);
        }
        boardArr.push_back(rowArr);
    }
    return boardArr;
}

}  // namespace

void ChessHandler::init(auth::Jwt* jwt) {
    g_jwt = jwt;
}

void ChessHandler::registerRoutes(http::Router& router) {
    using Handler = std::function<http::Response(const http::Request&)>;

    router.add("POST", "/api/v1/chess/new", Handler([](const http::Request& req) {
        int uid = authenticateUser(req);
        if (uid < 0) return http::Response::json(401, R"({"code":401,"message":"unauthorized"})");

        ChessGame game;
        game.sessionId = makeSessionId();
        game.playerId = uid;
        {
            std::lock_guard<std::mutex> lk(g_gamesMutex);
            g_games[game.sessionId] = game;
        }

        json root;
        root["code"] = 0;
        root["data"]["session_id"] = game.sessionId;
        root["data"]["message"] = "新对局已开始，你执黑先行";
        return http::Response::json(200, root.dump());
    }));

    router.add("POST", "/api/v1/chess/move", Handler([](const http::Request& req) {
        int uid = authenticateUser(req);
        if (uid < 0) return http::Response::json(401, R"({"code":401,"message":"unauthorized"})");

        auto body = json::parse(req.body, nullptr, false);
        if (body.is_discarded()) return http::Response::json(400, R"({"code":400,"message":"invalid body"})");

        std::string sid = body.value("session_id", "");
        int row = body.value("row", -1);
        int col = body.value("col", -1);

        if (row < 0 || row >= 15 || col < 0 || col >= 15)
            return http::Response::json(400, R"({"code":400,"message":"无效坐标"})");

        ChessGame* game = nullptr;
        {
            std::lock_guard<std::mutex> lk(g_gamesMutex);
            auto it = g_games.find(sid);
            if (it == g_games.end()) return http::Response::json(404, R"({"code":404,"message":"对局不存在"})");
            game = &it->second;
        }

        if (game->winner != 0) return http::Response::json(400, R"({"code":400,"message":"对局已结束"})");
        if (game->board[row][col] != 0) return http::Response::json(400, R"({"code":400,"message":"该位置已被占用"})");

        game->board[row][col] = 1;
        game->moveCount++;
        if (checkWin(*game, 1, row, col)) {
            game->winner = 1;
        }

        if (game->winner == 0) {
            auto [ar, ac] = aiMove(*game);
            game->board[ar][ac] = 2;
            game->moveCount++;
            if (checkWin(*game, 2, ar, ac)) {
                game->winner = 2;
            }
        }

        if (game->winner == 0 && game->moveCount >= 225) {
            game->winner = 3;
        }

        json root;
        root["code"] = 0;
        root["data"]["session_id"] = sid;
        root["data"]["winner"] = game->winner;
        root["data"]["move_count"] = game->moveCount;
        root["data"]["board"] = boardToJson(*game);
        return http::Response::json(200, root.dump());
    }));

    router.add("GET", "/api/v1/chess/state", Handler([](const http::Request& req) {
        int uid = authenticateUser(req);
        if (uid < 0) return http::Response::json(401, R"({"code":401,"message":"unauthorized"})");

        std::string sid = req.query("session_id");
        ChessGame* game = nullptr;
        {
            std::lock_guard<std::mutex> lk(g_gamesMutex);
            auto it = g_games.find(sid);
            if (it == g_games.end()) return http::Response::json(404, R"({"code":404,"message":"对局不存在"})");
            game = &it->second;
        }

        json root;
        root["code"] = 0;
        root["data"]["session_id"] = sid;
        root["data"]["winner"] = game->winner;
        root["data"]["move_count"] = game->moveCount;
        root["data"]["board"] = boardToJson(*game);
        return http::Response::json(200, root.dump());
    }));
}

}  // namespace evwang