# backend-language — EVANG 独立语言学习服务

C++20 / 复用主服务 http/net/util/db/auth 通用层源码 / CMake 构建。
部署方式：Web「服务管理」页上传二进制 → daemon 启动，**非 systemd 托管**。

上游依赖：仅共享主服务的 `jwt_secret` 用于自行鉴权；不连接主服务数据库。
主服务经 `/api/v1/language/*` 统一鉴权后透传到本服务。

---

## 1. 定位与职责

- **词库下发**：内置种子词库（英语基础 / 日语 N5），可通过 `/internal/sync-sets` 扩展。
- **学习进度**：`lang_progress` 表记录每个用户的每个单词 `learned` 状态。
- **答题积分**：`lang_quiz` 表记录答题结果（答对 +1 积分、标已学 +1 积分）。
- **全用户排名**：基于本服务 `users.points`，未参与用户默认 0 分也入榜。
- **10 选项测试**：一个单词 10 个释义选项（1 正确 + 9 干扰），打乱顺序。

点数**独立统计**：本服务 `users.points` 与主服务、股票服务的 points 完全隔离。

## 2. 架构

```
客户端 ──▶ main_server :80（Guard 鉴权）──▶ 透传 ──▶ language_server :8001
                                                       │
                                                       ├── db::Engine（db/lang/）
                                                       ├── users          ← 全用户积分基准
                                                       ├── lang_sets      ← 词库集合
                                                       ├── lang_words     ← 单词
                                                       ├── lang_progress  ← 学习进度
                                                       └── lang_quiz      ← 答题记录
```

端口由 `config.conf` 的 `http.language_port` 决定，改一处两端生效。
JWT 密钥从 `config.conf` 的 `jwt_secret` 自动读取，与主服务共享。

## 3. 启动参数

```
language_server [--port 8001] [--bind 0.0.0.0] [--data-root /home/user/data] [--jwt-secret xxx]
```

优先级：命令行 `--port` > `config.conf` `http.language_port` > 编译期默认 8001。
Web 上传时**启动命令留空**即可。

## 4. 数据库表（db/lang，5 张业务表）

数据库目录 `<data_root>/db/lang`，与主服务 / 股票服务数据互不干扰。
`db::Engine::bootstrapSchema()` 会自动建 `users` 表；业务表在 `ensureSchema()` 里
按需 `createTable`。

**表变更原则**（与主服务一致）：只追加列（给合理默认值）、只追加表；
禁止重命名/删列/改类型/改唯一键。

### users（唯一键 account）— 与主服务 users 同结构

`points` 列是**本服务独立积分**（标已学 +1、答对 +1 自增），与主服务点数隔离。
用户来源：① 主服务经 `/api/v1/language/internal/sync-users` 推送全量；
② 首次访问语言接口按 JWT 自动入表。

| 列 | 默认 | 说明 |
|----|------|------|
| id / account / display_name / password_hash / email(空) / phone(空) / global_role(normal) / affiliation(internal) / main_level(2) / sub_rank(1) / points(0) / appointed_by(空) / status(enabled) / created_at(空) / updated_at(空) |

### lang_sets（唯一键 language, level）— 词库集合

| 列 | 默认 | 说明 |
|----|------|------|
| id | 自增 | |
| language | — | 英语 / 日语 / … |
| level | — | 基础 / N5 / … |
| read_label | 空 | 读音标签（音标 / 假名） |
| created_at | 空 | |

### lang_words — 单词

| 列 | 默认 |
|----|------|
| id / set_id / word / kana(空) / meaning(空) / category(空) / example(空) / seq(0) |

### lang_progress（唯一键 user_id, set_id, word）— 学习进度

| 列 | 默认 | 说明 |
|----|------|------|
| user_id / set_id / word / learned(0) | 0 未学 / 1 已学（首次标已学 +1 积分） |
| updated_at | 空 | |

### lang_quiz — 答题记录

| 列 | 默认 | 说明 |
|----|------|------|
| id / user_id / set_id(0) / correct(0) | 答对数（答对 +1 积分） |
| total(0) | 总答题数 |
| created_at | 空 | |

## 5. 编码约定（同主服务，重点项重述）

- 命名空间：`evwang`。
- DB：`db::Engine::instance()`，全局 `g_dbMutex` 串行化所有 HTTP 请求的 DB 访问，
  Handler 无需额外加锁。写后显式 `persist(tableName)`。
- 鉴权：JWT 指针注入 Handler，所有业务接口强制校验；`/internal/*` 路径
  主服务转发层直接拦截 404，对外不可调用。
- 响应格式：统一 `{"code":0,"message":"ok","data":...}`。

## 6. API

| 方法 | 路径 | 说明 |
|------|------|------|
| GET | `/api/v1/language/sets` | 词库列表（含单词） |
| GET | `/api/v1/language/ranking` | 全用户积分排名（未参与默认 0 分也入榜） |
| POST | `/api/v1/language/progress` | 上报学习进度（标记已学 +1） |
| POST | `/api/v1/language/quiz` | 上报答题（答对 +1） |
| POST | `/api/v1/language/internal/sync-users` | 主服务推送全量用户 |

客户端测试：1 单词 = 10 选项（1 正确 + 9 干扰），打乱顺序展示。