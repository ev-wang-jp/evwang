# backend-stock — EVANG 独立股票服务

C++20 / 复用主服务 http/net/util/db/auth 通用层源码 / CMake 构建。
部署方式：Web「服务管理」页上传二进制 → daemon 启动，**非 systemd 托管**。

上游依赖：仅共享主服务的 `jwt_secret` 用于自行鉴权；不连接主服务数据库。
主服务经 `/api/v1/assistant/stock/*` 统一鉴权后透传到本服务。

---

## 1. 定位与职责

- **行情代理**：转发新浪实时行情（`hq.sinajs.cn` GBK 实时行情、JSON 市场列表）。
- **量化交易模子**：6 张量化相关表已建好（见 §4），后续定时抓取、K 线聚合、
  策略、持仓、交易等业务逻辑逐步填充，**表结构已定稿不再改**。

## 2. 架构

```
客户端 ──▶ main_server :80（Guard 鉴权）──▶ 透传 ──▶ stock_server :8000
                                                         │
                                                         ├── db::Engine（db/stock/）
                                                         ├── stk_symbols
                                                         ├── stk_quotes
                                                         ├── stk_klines
                                                         ├── stk_strategies
                                                         ├── stk_positions
                                                         └── stk_trades
```

端口由 `config.conf` 的 `http.stock_port` 决定，改一处两端生效。
JWT 密钥从 `config.conf` 的 `jwt_secret` 自动读取，与主服务共享。

## 3. 启动参数

```
stock_server [--port 8000] [--bind 0.0.0.0] [--data-root /home/user/data] [--jwt-secret xxx]
```

优先级：命令行 `--port` > `config.conf` `http.stock_port` > 编译期默认 8000。
Web 上传时**启动命令留空**即可。

## 4. 数据库表（db/stock，6 张业务表）

数据库目录 `<data_root>/db/stock`，与主服务 / 语言服务数据互不干扰。
`db::Engine::bootstrapSchema()` 会自动建 `users` 表（带 `points` 列），
是全用户积分排名的基准；本服务的业务表在 `ensureSchema()` 里按需 `createTable`。

**表变更原则**（与主服务一致）：只追加列（给合理默认值）、只追加表；
禁止重命名/删列/改类型/改唯一键。

### stk_symbols（唯一键 code）— 股票基础信息

| 列 | 默认 | 说明 |
|----|------|------|
| id | 自增 | 主键 |
| code | — | 代码（如 sh600519） |
| name | — | 名称（如 贵州茅台） |
| market | — | 市场（sh / sz / bj） |
| industry | 空 | 行业 |
| enabled | 1 | 是否启用 |
| created_at | 空 | |

### stk_quotes（唯一键 code, ts）— 实时行情快照

定时从新浪抓取落盘，可按时间范围查询历史快照。

| 列 | 默认 | 说明 |
|----|------|------|
| id | 自增 | |
| code | — | 股票代码 |
| ts | — | Unix 时间戳（秒） |
| open | 0 | 开盘价 |
| high | 0 | 最高 |
| low | 0 | 最低 |
| close | 0 | 收盘 / 现价 |
| prev_close | 0 | 昨收 |
| volume | 0 | 成交量 |
| amount | 0 | 成交额 |

### stk_klines（唯一键 code, period, ts）— K 线

`period` 取值：`1m` / `5m` / `15m` / `30m` / `60m` / `D` / `W` / `M`。

| 列 | 默认 |
|----|------|
| id / code / period / ts / open(0) / high(0) / low(0) / close(0) / volume(0) / amount(0) |

### stk_strategies — 量化策略定义

| 列 | 默认 | 说明 |
|----|------|------|
| id | 自增 | |
| user_id | — | 所属用户 |
| name | — | 策略名 |
| kind | — | 类型（预留扩展：ma_cross / rsi / custom …） |
| params | 空 | JSON 序列化的策略参数 |
| status | draft | draft / running / paused / stopped |
| created_at | 空 | |

### stk_positions（唯一键 user_id, strategy_id, code）— 持仓

`strategy_id = 0` 表示手动持仓（非策略管理）。

| 列 | 默认 |
|----|------|
| id / user_id / strategy_id(0) / code / quantity(0) / cost_price(0) / updated_at(空) |

### stk_trades — 交易记录

| 列 | 默认 | 说明 |
|----|------|------|
| id | 自增 | |
| user_id | — | |
| strategy_id | 0 | 0 = 手动 |
| code | — | |
| side | — | buy / sell |
| quantity | 0 | |
| price | 0 | |
| amount | 0 | price × quantity |
| ts | — | Unix 时间戳（秒） |

## 5. 编码约定（同主服务，重点项重述）

- 命名空间：`evwang`。
- DB：`db::Engine::instance()`，写后显式 `persist(tableName)`。
- 子服务自行处理生命周期（启动开引擎+ensureSchema、退出 `persistAll()`）。
- 鉴权：JWT 指针注入 Handler，当前行情接口暂不强制校验；后续量化接口强制校验。
- 响应格式：`http::Response::json(status, {"code",0,"message":"ok","data":...})`。

## 6. API

| 方法 | 路径 | 说明 |
|------|------|------|
| GET | `/api/v1/assistant/stock/quote?list=sh600519,sz000001` | 实时行情（GBK 原样透传） |
| GET | `/api/v1/assistant/stock/list?node=hs_a&page=1` | 市场列表（JSON 原样透传） |
| GET | `/api/v1/stock/ping` | 连通性自检 |

> 量化接口占位（后续开发）：行情落盘、K 线查询、策略 CRUD、持仓查询、交易记录。
> 表已建好，接口按业务需要追加，不破坏表结构。