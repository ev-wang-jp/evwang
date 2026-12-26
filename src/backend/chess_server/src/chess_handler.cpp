#include "chess_handler.h"
#include "util/log.h"
#include <nlohmann/json.hpp>
#include <utility>

using json = nlohmann::json;

namespace evwang {

namespace {

auth::Jwt* g_jwt = nullptr;

// 在指定棋盘上判断 player 是否在 (row, col) 处形成五连
bool checkWin(int board[15][15], int player, int row, int col) {
    const int dirs[4][2] = {{0,1}, {1,0}, {1,1}, {1,-1}};
    for (auto& d : dirs) {
        int count = 1;
        for (int i = 1; i < 5; i++) {
            int r = row + d[0]*i, c = col + d[1]*i;
            if (r < 0 || r >= 15 || c < 0 || c >= 15 || board[r][c] != player) break;
            count++;
        }
        for (int i = 1; i < 5; i++) {
            int r = row - d[0]*i, c = col - d[1]*i;
            if (r < 0 || r >= 15 || c < 0 || c >= 15 || board[r][c] != player) break;
            count++;
        }
        if (count >= 5) return true;
    }
    return false;
}

bool hasEmptyCell(int board[15][15]) {
    for (int r = 0; r < 15; r++)
        for (int c = 0; c < 15; c++)
            if (board[r][c] == 0) return true;
    return false;
}

// 简化评分法 AI：遍历所有空位，按周围己方/敌方子数打分，取最高分
std::pair<int,int> aiMove(int board[15][15]) {
    int bestScore = -1, bestR = 7, bestC = 7;
    for (int r = 0; r < 15; r++) {
        for (int c = 0; c < 15; c++) {
            if (board[r][c] != 0) continue;
            int score = 0;
            for (int dr = -2; dr <= 2; dr++) {
                for (int dc = -2; dc <= 2; dc++) {
                    int nr = r+dr, nc = c+dc;
                    if (nr<0||nr>=15||nc<0||nc>=15) continue;
                    if (board[nr][nc] == 2) score += 10;
                    if (board[nr][nc] == 1) score += 8;
                }
            }
            if (score > bestScore) { bestScore = score; bestR = r; bestC = c; }
        }
    }
    if (bestScore <= 0 && board[7][7] == 0) return {7, 7};  // 开局天元
    return {bestR, bestC};
}

int authenticateUser(const http::Request& req) {
    if (!g_jwt) return 0;
    auto authIt = req.headers.find("authorization");
    if (authIt == req.headers.end()) return -1;
    std::string token = authIt->second;
    if (token.substr(0, 7) == "Bearer ") token = token.substr(7);
    auth::JwtClaims claims;
    if (!g_jwt->verify(token, claims)) return -1;
    try { return std::stoi(claims.uid); } catch (...) { return -1; }
}

http::Response badJson(int code, const char* msg) {
    json j;
    j["code"] = code;
    j["message"] = msg;
    j["data"] = nullptr;
    return http::Response::json(code, j.dump());
}

}  // namespace

void ChessHandler::init(auth::Jwt* jwt) {
    g_jwt = jwt;
}

void ChessHandler::registerRoutes(http::Router& router) {
    using Handler = std::function<http::Response(const http::Request&)>;

    // 无状态 AI 落子：客户端传入当前完整棋盘 + 玩家最后一手坐标，
    // 服务端只返回 AI 该走的坐标与胜负结果，不保存任何对局。
    router.add("POST", "/api/v1/chess/ai-move", Handler([](const http::Request& req) {
        int uid = authenticateUser(req);
        if (uid < 0) return badJson(401, "unauthorized");

        auto body = json::parse(req.body, nullptr, false);
        if (body.is_discarded()) return badJson(400, "invalid body");

        if (!body.contains("board") || !body["board"].is_array() ||
            body["board"].size() != 15)
            return badJson(400, "棋盘必须是 15x15 二维数组");

        int board[15][15] = {};
        for (int r = 0; r < 15; r++) {
            if (!body["board"][r].is_array() || body["board"][r].size() != 15)
                return badJson(400, "棋盘必须是 15x15 二维数组");
            for (int c = 0; c < 15; c++) {
                int v = body["board"][r][c].is_number_integer()
                            ? body["board"][r][c].get<int>() : -1;
                if (v < 0 || v > 2) return badJson(400, "棋盘取值只能是 0(空)/1(玩家)/2(AI)");
                board[r][c] = v;
            }
        }

        int lastRow = body.value("last_row", -1);
        int lastCol = body.value("last_col", -1);

        int winner = 0;
        if (lastRow >= 0 && lastRow < 15 && lastCol >= 0 && lastCol < 15 &&
            board[lastRow][lastCol] == 1 && checkWin(board, 1, lastRow, lastCol))
            winner = 1;  // 玩家已连五，AI 无需落子

        int aiRow = -1, aiCol = -1;
        if (winner == 0) {
            if (!hasEmptyCell(board)) {
                winner = 3;  // 棋盘已满，平局
            } else {
                auto [r, c] = aiMove(board);
                aiRow = r;
                aiCol = c;
                board[r][c] = 2;
                if (checkWin(board, 2, r, c)) {
                    winner = 2;
                } else if (!hasEmptyCell(board)) {
                    winner = 3;
                }
            }
        }

        json root;
        root["code"] = 0;
        root["data"]["winner"] = winner;   // 0 继续 / 1 玩家胜 / 2 AI 胜 / 3 平局
        root["data"]["ai_row"] = aiRow;
        root["data"]["ai_col"] = aiCol;
        return http::Response::json(200, root.dump());
    }));
}

}  // namespace evwang