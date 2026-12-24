# 五子棋服务（chess_server）

独立子服务，运行在 `:8005`，主服务 `:80` 反向代理 `/api/v1/chess/*` 到此服务。

## 架构

```
前端 Chess.vue
  ↓
主服务 /api/v1/chess/new | /move | /state  →  chess_server :8005
  ↓
内存中的 15×15 棋盘 + 简化 AI（评分法）
```

## API

| 方法 | 路径 | 说明 |
|------|------|------|
| POST | `/api/v1/chess/new` | 创建新对局，返回 session_id |
| POST | `/api/v1/chess/move` | 玩家落子（row, col），AI 自动回应 |
| GET  | `/api/v1/chess/state` | 查询当前棋盘状态 |

## 编译 & 启动

```bash
# 编译
bash script/backend/back_chess_server_build.sh

# 手动启动（systemd 自动启动时无需手动）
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

- 玩家执黑（⚫）先行
- AI 执白（⚪）自动落子
- 五子连珠判定胜负