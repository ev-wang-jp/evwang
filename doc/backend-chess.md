# 五子棋服务（chess_server）

独立子服务，运行在 `:8005`，主服务 `:80` 反向代理 `/api/v1/chess/*` 到此服务。

## 定位

**人 vs AI 单机对战**。对局状态（棋盘、轮到谁、胜负）全部保存在**客户端本地**，
服务端**不保存任何对局**——它只是一个无状态的"AI 计算器"：

- 玩家在本地棋盘上落子
- 玩家落完这一手后，把**当前完整棋盘** + 刚下的坐标 POST 给服务端
- 服务端判断玩家是否已五连；否则用简化评分法 AI 算出白方该走的位置，返回坐标
- 客户端把 AI 这一步画到本地棋盘上，继续下一轮

服务端不连数据库、不存 session、重启无影响（反正本来就没状态）。

## 架构

```
前端 Chess.vue（本地持有 15×15 棋盘，单机逻辑全在前端）
  ↓ 玩家每落一子，才调一次 API
主服务 POST /api/v1/chess/ai-move  →  chess_server :8005（无状态）
  ↓
收到整盘棋盘 → 查玩家是否五连 → 否则评分法选 AI 最佳空位 → 返回坐标
```

## API

| 方法 | 路径 | 说明 |
|------|------|------|
| POST | `/api/v1/chess/ai-move` | 无状态 AI 落子计算 |

### POST /api/v1/chess/ai-move

请求体：

```json
{
  "board":     [[0,0,...], ...],   // 15×15 二维数组，0=空 1=玩家黑 2=AI白
  "last_row":  7,                  // 玩家刚落子的行（0-14）
  "last_col":  7                   // 玩家刚落子的列（0-14）
}
```

响应：

```json
{
  "code": 0,
  "data": {
    "winner":  0,    // 0=继续 / 1=玩家胜 / 2=AI胜 / 3=平局
    "ai_row":  8,    // winner=0 时有效，AI 该落子的行
    "ai_col":  7     // winner=0 时有效，AI 该落子的列
  }
}
```

说明：
- `winner=1` 表示玩家在 `(last_row, last_col)` 已连成五，AI 不再落子（`ai_row/col = -1`）
- `winner=2` 表示 AI 这一步后连成五
- `winner=3` 表示棋盘已满（225 子）平局
- 鉴权沿用主服务 JWT；未传或密钥失效返回 401

## 编译 & 启动

```bash
# 编译
bash script/backend/back_chess_server_build.sh

# 生产：经 Web「服务管理」页上传二进制 → 落盘 services/<uid>_chess.bin
#       → 点「启动」，主服务以 daemon（setsid/nohup）方式拉起，脱离终端常驻
#       不走 systemd（仅 main_server 由 systemd 托管）
# 手动启动（仅本地调试用）：
./output/backend/chess_server --port 8005 --jwt-secret <your_secret>
```

## 配置

`config.conf` 中：
```ini
http.chess_port = 8005
# http.chess_target = http://127.0.0.1:8005  # 留空自动拼接
```

## 前端入口

侧边栏 → 五子棋对弈 → `/chess`

- 玩家执黑（⚫）先行，棋盘与对局状态全部由前端本地维护
- 玩家每落一子 → 前端把整盘 POST 到 `/api/v1/chess/ai-move`
- 服务端返回 AI 坐标后，前端在本地棋盘上画出白方（⚪）落子
- 五子连珠由前端本地先判一次（体验即时），服务端返回的 `winner` 作为权威结论