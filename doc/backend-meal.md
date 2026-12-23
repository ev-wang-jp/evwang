# backend-meal — EVANG 独立餐品服务（吃了么）

C++20 / 复用主服务 http/net/util/db/auth 通用层源码 / CMake 构建。
部署方式：Web「服务管理」页上传二进制 → daemon 启动，**非 systemd 托管**。

上游依赖：仅共享主服务的 `jwt_secret` 用于自行鉴权；不连接主服务数据库。
主服务经 `/api/v1/meal/*` 透传到本服务（匿名可访问，按 JWT 可选识别身份）。

---

## 1. 定位与职责

- **菜品浏览**：内置 6 道默认菜品种子入库，保证首屏非空。
- **菜品上传**：上传菜品（名称 / 分类 / 用料 / 做法步骤），做法为可增删的步骤列表、按换行存储。
- **分类筛选**：8 个内置菜系白名单（川菜 / 粤菜 / 湘菜 / 鲁菜 / 东北菜 / 家常菜 / 西餐 / 小吃），上传时白名单校验。
- **热度点击计数**：点击菜品 `clicks + 1`，驱动热度排序与排行。
- **匿名放行**：作为对外公开页，匿名一律按 `guest` 放行；提供合法 Bearer token 时解析出真实身份记录上传者。

## 2. 架构

```
客户端 ──▶ main_server :80（/api/v1/meal/*）──▶ 透传 ──▶ meal_server :8002
                                                           │
                                                           └── db::Engine（db/meal/）
                                                               ├── users           ← 登录用户身份
                                                               ├── meal_dishes     ← 菜品
                                                               ├── meal_ingredients ← 用料库
                                                               └── meal_seasonings ← 调料库
```

端口由 `config.conf` 的 `http.meal_port` 决定，改一处两端生效。
JWT 密钥从 `config.conf` 的 `jwt_secret` 自动读取，与主服务共享。

## 3. 启动参数

```
meal_server [--port 8002] [--bind 0.0.0.0] [--data-root /home/user/data] [--jwt-secret xxx]
```

优先级：命令行 `--port` > `config.conf` `http.meal_port` > 编译期默认 8002。
Web 上传时**启动命令留空**即可（端口与密钥自动从 `config.conf` 读取）。

## 4. 数据库表（db/meal，3 张业务表）

数据库目录 `<data_root>/db/meal`，与主服务 / 股票 / 语言服务数据互不干扰。
`db::Engine::bootstrapSchema()` 自动建 `users` 表；业务表 `meal_dishes` /
`meal_ingredients` / `meal_seasonings` 在 `ensureSchema()` 里按需 `createTable`，
并在首启（表空）时写入内置菜品种子。

**表变更原则**（与主服务一致）：只追加列（给合理默认值）、只追加表；
禁止重命名/删列/改类型/改唯一键。

### meal_dishes — 菜品

| 列 | 默认 | 说明 |
|----|------|------|
| id | 自增 | 主键 |
| name | — | 菜名 |
| category | — | 分类（8 类白名单） |
| image | 空 | 菜品图片 |
| clicks | 0 | 热度点击计数 |
| ingredients | 空 | 用料 |
| seasonings | 空 | 调料 |
| method | 空 | 做法步骤（按换行 `\n` 存储） |
| uploader | 空 | 上传者账号名（系统内置为「系统」） |
| uploader_id | 0 | 上传者 uid（0 = 系统内置） |
| created_at | 空 | Unix 时间戳（秒） |
| status | approved | 审核状态（pending / approved / rejected） |
| approver_id | 0 | 审核者 uid |

### meal_ingredients — 用料库

| 列 | 默认 | 说明 |
|----|------|------|
| id | 自增 | 主键 |
| name | — | 用料名称 |
| image | 空 | 用料图片 |

### meal_seasonings — 调料库

| 列 | 默认 | 说明 |
|----|------|------|
| id | 自增 | 主键 |
| name | — | 调料名称 |
| image | 空 | 调料图片 |

## 5. 编码约定（同主服务，重点项重述）

- 命名空间：`evwang`。
- DB：`db::Engine::instance()`，全局 `g_dbMutex` 串行化所有 HTTP 请求的 DB 访问，
  Handler 无需额外加锁；写后显式 `persist(tableName)`。
- 鉴权：JWT 指针注入 Handler，匿名按 `guest` 放行（不强制登录），
  合法 token 解析真实身份后按需 `ensureUser()` 入表，用于记录上传者。
- SQL 值统一 `sqlEscape()`（单引号 → `''`）转义，防注入。
- 响应格式：统一 `{"code":0,"message":"ok","data":...}`，错误用
  `errJson(status, code, msg)`。

## 6. API

| 方法 | 路径 | 说明 |
|------|------|------|
| GET | `/api/v1/meal/ping` | 连通性自检（返回 `"pong"`） |
| GET | `/api/v1/meal/dishes` | 菜品列表 + 分类白名单（按 id 倒序） |
| POST | `/api/v1/meal/dishes` | 上传菜品（`name`/`category` 必填，分类白名单校验） |
| POST | `/api/v1/meal/dishes/{id}/click` | 点击热度 +1（返回更新后菜品） |

> 上传请求体：`{"name","category","ingredients","method"}`；前端做法为可增删步骤列表，
> 提交时 `steps.join('\n')` 存入 `method`。点击计数与上传共用 `/api/v1/meal/dishes/` 前缀，
> 路由按尾斜杠最长前缀匹配区分（避免抢占上传路由）。

Web 前端对接：`/meal` 页（`Meal.vue`）分类筛选、热度/最新排序、只看我上传的、
热度排行，上传弹窗做法为可增删步骤列表，详见 [frontend-web.md](frontend-web.md)。