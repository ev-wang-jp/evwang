# backend-main — EVANG 主服务

C++20 / 自研 HTTP+路由+静态托管 / 自研单文件表引擎 / CMake 构建。
统一网络入口、鉴权签发、全业务 API、反向代理到子服务。
**部署方式**：`sudo bash script/backend/back_server_install.sh`（运行即删旧二进制/前端重装，数据保留），
systemd 托管 `main_server.service`。

子服务详见：[backend-stock.md](backend-stock.md)（股票行情/量化）、
[backend-language.md](backend-language.md)（词库/积分/排名）、
[backend-meal.md](backend-meal.md)（菜品/上传/点击热度）。

---

## 1. 架构边界

```
浏览器 / PC 助手 ──▶ main_server :80
                        ├─ 全业务 API
                        ├─ 静态托管（前端 dist/）
                        ├─ /api/v1/assistant/stock/* ──▶ stock_server :8000
                        ├─ /api/v1/language/*       ──▶ language_server :8001
                        ├─ /api/v1/meal/*           ──▶ meal_server :8002
                        ├─ /api/v1/lead/*           ──▶ lead_server :8003
                        ├─ /api/v1/llm/*            ──▶ llm_server :8004
                        ├─ /api/v1/chess/*          ──▶ chess_server :8005
                        └─ /api/v1/videos/*        ──▶ video_server :8006
```

**主服务是唯一对外入口**，子服务端口不暴露。主服务对转发路径统一鉴权后透传，
子服务用共享 `jwt_secret` 自行校验，业务数据与点数**各自独立**，
子服务不连接主服务数据库、不心跳、不同步业务。

## 2. 部署模型

### 2.1 单根目录（安装后新增的文件都在一处）

默认 `/home/user/data`，可 `--data-root` 指定。安装脚本运行即删旧二进制与前端、
装新的（**数据目录保留不动**）：

```
/home/user/data/
├── bin/main_server    主服务二进制（systemd 启动）
├── web/               前端静态页（index.html + assets/，main_server 托管）
├── config/config.conf 主 + 子服务共享配置（含 jwt_secret）
├── logs/              运行日志（evwang.log，追加写入、无轮转）
├── db/                所有数据库（自研单文件表引擎，一表一 .tbl）
│   ├── main/          主服务库（24 个 *.tbl 单文件表）
│   ├── stock/         股票服务库（stock_server 首次启动后生成）
│   ├── lang/          语言服务库（language_server 首次启动后生成）
│   ├── meal/          餐品服务库（meal_server 首次启动后生成）
│   ├── lead/          获客用量库（lead_server 首次启动后生成）
│   ├── llm/           AI 网关库（llm_server 首次启动后生成）
│   ├── chess/         五子棋库（chess_server 首次启动后生成）
│   └── video/         视频点播库（video_server 首次启动后生成）
├── res/               资源文件区
│   ├── files/         文件管理（网盘）上传的文件
│   ├── videos/        视频文件（主服务首次启动自动创建）
│   ├── softwares/     软件安装包（上传后按需创建）
│   ├── showcases/     门面图 / 附件（上传后按需创建）
│   └── projects.json  项目管理元数据（名称 / 重要性 / 成员 / 版本 / 介绍，自营项目同源读取）
└── services/          Web 上传的子服务二进制 <uid>_<name>.bin
```

#### 系统级新增（root 下）

| 位置 | 内容 | 说明 |
|------|------|------|
| `/etc/systemd/system/main_server.service` | systemd 单元 | 开机自启、崩溃自动重启 |
| 系统账号 `evwang` | `useradd -r` 创建 | nologin、无 home，仅用于跑服务 |

#### 各目录资源占用

| 目录 | 内容 | 占用 |
|------|------|------|
| bin/main_server | 单文件二进制 | 数 MB（随功能增长） |
| web/ | 前端 dist | 数百 KB ~ 数 MB |
| config/config.conf | 配置 | < 1 KB |
| logs/evwang.log | 单文件日志 | 随运行持续增长（无自动轮转） |
| db/main/ | 24 个 .tbl | 随数据增长 |
| db/stock / db/lang / db/meal / db/lead / db/llm / db/chess / db/video/ | 子服务 .tbl | 子服务首次启动后生成 |
| res/files / res/videos / res/softwares / res/showcases/ | 上传文件 | 取决于上传量 |
| res/projects.json | 项目管理元数据（自营项目同源展示） | < 数 KB（随项目数增长） |
| services/ | 子服务二进制 | 每个数 MB |

#### 安装后各阶段的文件变化

1. **刚装完**：bin/web/config/logs/db/{main,stock,lang,meal,lead,llm,chess,video}/res/{files,videos,softwares,showcases,avatars}/services 已建；
   db/main 为空，等待首次启动。
2. **主服务首次启动**：db/main 写入 24 个 `.tbl`（bootstrapSchema 落盘），
   logs/evwang.log 开始写入。
3. **Web 上传并启动子服务后**：services/ 出现子服务二进制；其余 7 个子服务复用同一份
   引擎 schema，首次启动会先建 24 张主表再追加业务表，物理上分别落盘各自 db 目录
   （其中 24 张主表大多为空、业务不使用；业务表数量以各子服务实际启动为准）。
4. **上传视频 / 门面 / 软件 / 网盘文件后**：res/videos、res/showcases、res/softwares、res/files 出现对应文件。

### 2.2 安装脚本

```bash
# 运行即：删旧 systemd 单元 / 杀残留进程 / 删旧二进制与前端 / 装新 / 重启（数据保留）
sudo bash script/backend/back_server_install.sh

# 产物：/home/user/data + main_server.service
```

脚本无 update / uninstall / migrate 多模式，**install 就是重装**。

### 2.3 子服务部署

子服务**不是** systemd 托管，通过 Web「服务管理」页上传二进制 → 落盘
`services/<uid>_<name>.bin` → 点「启动」以 daemon（setsid/nohup）运行。
启动命令留空即可，自动读 config 的端口和密钥。

## 3. 端口与配置（一处设置，两端生效）

只在 `config.conf` 里改一处：

```ini
http.port          = 80
http.stock_port    = 8000       # 主服务代理目标 + stock_server 监听
http.language_port = 8001       # 主服务代理目标 + language_server 监听
http.meal_port     = 8002       # 主服务代理目标 + meal_server 监听
http.lead_port     = 8003       # 主服务代理目标 + lead_server 监听
http.llm_port      = 8004       # 主服务代理目标 + llm_server 监听
http.chess_port    = 8005       # 主服务代理目标 + chess_server 监听
http.video_port    = 8006       # 主服务代理目标 + video_server 监听
jwt_secret         = xxx        # 与子服务共享
```

`stock_target` / `language_target` / `meal_target` / `lead_target` / `llm_target` / `chess_target` / `video_target` 留空时自动按端口拼 `http://127.0.0.1:<port>`；
跨主机部署时才显式指定。子服务未传 `--port` / `--jwt-secret` 时自动从同一份配置读。

## 4. 鉴权与响应格式

- 登录 `POST /api/v1/auth/login` → 主服务签发 Bearer JWT（HS256）。
- 所有业务 API 经 `util/guard.h` 统一鉴权守卫，按路径匹配角色权限。
- 子服务调用主服务 API 时，主服务把 `Authorization` 头透传给子服务。
- 统一响应：`{"code":0,"message":"ok","data":...}`；错误时 `code != 0`、
  HTTP 状态码对应（401/403/404/409/500）。
- ≥500 错误优先透传后端返回的 `message`，不硬编码。

## 5. 编码约定

| 项 | 约定 |
|----|------|
| 命名空间 | 全部在 `evwang` 下 |
| HTTP 框架 | `http::Router` 注册路径，`http::Gateway` 启监听 |
| DB 访问 | `db::Engine::instance()` 单例；全局 `g_dbMutex` 串行化，HTTP handler 直接调 |
| 表变更 | 只追加列（给合理默认值）、只追加表；禁止重命名/删列/改类型/改唯一键 |
| 落盘时机 | 写操作后显式 `persist(tableName)`；启动时 `bootstrapSchema()` 自动建缺表 |
| Handler | 每条路由 lambda 里直接 new Response 并返回；不抛异常 |
| 日志 | `log::info/warn/error`，进程启动调 `log::init(path, level)` |
| 子服务转发 | 主服务 Handler 调 `http::Gateway` 转发，保 Authorization 头 |

## 6. API 列表（主服务路径）

非 `/api/v1/` 的 GET/HEAD 由内置静态服务器接管（SPA 回退 `index.html`）。

### 鉴权 / 用户 / 组织

| 方法 | 路径 | 说明 |
|------|------|------|
| POST | `/api/v1/auth/login` | 登录（账号+密码+短信验证码） |
| POST | `/api/v1/auth/refresh` | 刷新 access token（单次轮换） |
| POST | `/api/v1/auth/logout` | 登出（撤销 refresh） |
| GET | `/api/v1/auth/me` | 当前用户信息 |
| GET | `/api/v1/users` `/basic` `/managers` | 用户列表 / 精简列表 / 管理层 |
| POST | `/api/v1/users` | 管理端建号（注册走登录接口的手机号验证码通道） |
| GET/PUT/DELETE | `/api/v1/users/{id}` | 详情 / 更新 / 删除 |
| POST | `/api/v1/users/{id}/approve` `/enable` `/disable` | 审批 / 启停用 |
| POST | `/api/v1/users/grant-points` | 授积分（主服务点数，与子服务隔离） |
| PUT | `/api/v1/me/profile` | 更新当前用户资料 |
| POST | `/api/v1/me/avatar` | 上传当前用户头像 |
| GET | `/api/v1/users/avatar` | 读取用户头像 |
| GET/POST/PUT/DELETE | `/api/v1/departments{/{id}}` | 部门 |

### 文件

| 方法 | 路径 | 说明 |
|------|------|------|
| GET/POST/PUT/DELETE | `/api/v1/fs/{tree,upload,mkdir,rename,delete,download}` | 文件管理 |

### 邮件 / 留言

| 方法 | 路径 | 说明 |
|------|------|------|
| POST/GET | `/api/v1/mails/send` `/api/v1/mails/draft` `/api/v1/mails` `/{id}` | 内部邮件（发信 / 存草稿 / 列表 / 详情） |
| PUT/DELETE | `/api/v1/mails/{id}` | 已读 / 删除 |
| POST | `/api/v1/contact` | 对外联系表单 |
| GET/PUT/DELETE | `/api/v1/messages{/{id}}` | 留言管理 |

### 即时沟通 / 会议

| 方法 | 路径 | 说明 |
|------|------|------|
| GET | `/api/v1/chat/channels` `/friends` | 频道列表 / 好友列表 |
| POST | `/api/v1/chat/groups` `/direct` | 建群 / 发起单聊 |
| GET | `/api/v1/chat/history` | 历史 |
| POST | `/api/v1/chat/messages` | 发消息 |
| GET/POST | `/api/v1/meeting/rooms` `/room` | 会议 |
| POST | `/api/v1/meeting/{leave,close,rename}` | 离会 / 关 / 更名 |

### 网络 / 内容

| 方法 | 路径 | 说明 |
|------|------|------|
| GET/POST/PUT/DELETE | `/api/v1/net/sites{/{id}}` | 反代站点 |
| POST | `/api/v1/net/reload` | 重载反代 |
| GET/POST/PUT/DELETE | `/api/v1/net/firewall{/status}` | 防火墙端口规则（firewall_ports 表）/ 状态查询 |
| GET/POST | `/api/v1/site/showcases{/{id}}` `third-services{/{id}}` | 门面 / 第三方 |
| GET | `/api/v1/site/contact` | 站点联系信息 |
| PUT/DELETE | `/api/v1/site/manage/showcases{/{id}}` `third-services{/{id}}` | 后台管理 |
| POST | `/api/v1/site/manage/showcases/image` | 门面图上传 |

> 视频点播功能已由独立 `video_server`（:8006）实现，主服务透传 `/api/v1/videos/*`
> 并负责扣费（扣用户点数 + 写 points_log）。详见 [backend-video.md](backend-video.md)。

### 项目 / 自营项目

| 方法 | 路径 | 说明 |
|------|------|------|
| GET | `/api/v1/projects` | 项目列表（内部 1 级+，仅查看） |
| POST | `/api/v1/projects` | 创建项目（内部 4 级+，创建人自动入组，可带初始成员） |
| PUT | `/api/v1/projects/{id}` | 编辑项目（内部 4 级+，名称 / 重要性 / 版本 / 介绍） |
| DELETE | `/api/v1/projects/{id}` | 删除项目（内部 4 级+） |
| POST/DELETE | `/api/v1/projects/{id}/members` | 添加 / 移除成员（内部 4 级+） |
| GET | `/api/v1/self-apps` | 自营项目公开列表（同源展示项目管理项目：名称 / 介绍 / 版本下载路径） |

项目字段：名称 `name` / 重要性 `importance`（1=低 2=中 3=高）/ 成员 `members`（账号数组）/
版本 `version` / 介绍 `desc`。

权限规则：**1~3 级仅可查看**列表，**4 级及以上**可创建 / 编辑 / 删除 / 成员管理（超管恒通过）。

项目为轻量管理，**不落单文件表引擎**，基于文件系统存储：项目管理元数据统一写入
`<data_root>/res/projects.json`。自营项目**不再单独存储**，公开列表直接读取项目数据
映射为自营项目结构（`slug=项目 id`、`name`、`desc`、`version`、`time`、`path`），默认无数据。

自营项目对外仅暴露列表与下载：下载路径沿用静态托管约定
`<static_root>/apps/<id>/<id>-v<version>.tar.gz`，版本为空则不提供下载。点进具体项目只展示
介绍并可下载对应版本压缩包。

### 获客线索（leadgen）

| 方法 | 路径 | 说明 |
|------|------|------|
| POST | `/api/v1/leadgen/tasks` | 创建抓取任务（关键词 / 平台 / 意向词 / 评论上限） |
| GET | `/api/v1/leadgen/tasks` | 任务列表 |
| GET | `/api/v1/leadgen/tasks/{id}` | 任务详情（含进度与结果） |
| DELETE | `/api/v1/leadgen/tasks/{id}` | 删除任务 |

> 任务数据存内存，与 `frontend/web` 的 `/leadgen` 页、`frontend/leadapp` 爬虫工程配套。

### 子服务透传（实际实现在子服务）

| 路径 | 透传到 | 详见 |
|------|--------|------|
| `/api/v1/assistant/stock/{quote,list}` | stock_server :8000 | [backend-stock.md](backend-stock.md) |
| `/api/v1/language/{sets,ranking,progress,quiz}` | language_server :8001 | [backend-language.md](backend-language.md) |
| `/api/v1/meal/{ping,dishes,dishes/{id}/click}` | meal_server :8002 | [backend-meal.md](backend-meal.md) |
| `/api/v1/lead/*` | lead_server :8003 | 主服务转发（用量控制） |
| `/api/v1/llm/*` | llm_server :8004 | 主服务转发（AI 网关） |
| `/api/v1/chess/{new,move,state}` | chess_server :8005 | [backend-chess.md](backend-chess.md) |
| `/api/v1/videos/{,play,stream}` | video_server :8006 | [backend-video.md](backend-video.md) |
| `/api/v1/language/internal/*` | —（直接返回 404，外部不可调用） | 主服务内部接口 |

> meal_server 未启动时，主服务返回统一友好提示「餐品服务暂不可用，请稍后重试」，
> 原始错误仅记日志；前端对相同错误提示 5 秒去重、只弹一次。

### 其他

| 方法 | 路径 | 说明 |
|------|------|------|
| POST | `/api/v1/squad/{create,join,leave,close}` | Squad |
| GET | `/api/v1/squad/list` `/members` | Squad 列表 |
| GET | `/api/v1/sys/stats`（5 级+） | 系统监控 |
| GET | `/api/v1/system/services` | 系统服务清单 |
| GET/POST | `/api/v1/services` `/approve` | 上传 / 审批子服务 |
| POST | `/api/v1/services/{id}/start\|stop` | 启停子服务 |
| POST | `/api/v1/sms/send` | 验证码短信（沙箱返回 mock_code） |
| GET | `/api/v1/assistant/ping` `/providers` | 探活 / AI 供应商 |
| POST | `/api/v1/assistant/ai/chat` | AI 对话（SSE 流式） |
| GET | `/health` | 存活探针 |

## 7. 数据库表设计（主服务 db/main，24 张表）

表结构以 `src/backend/server/src/db/engine.cpp` `bootstrapSchema()` 实际建表为准。
列全字符串存储，无外键。
主键列统一 `id`（自增），时间列统一 `created_at` / `updated_at`。

### 7.1 账号 / 鉴权 / 组织

**users**（唯一键 account）— 用户账号，`points` 列是**主服务独立点数**
（超管手动发放/扣减），与 stock_server / language_server 的 points 完全隔离。

| 列 | 默认 | 说明 |
|----|------|------|
| id | 自增 | 主键 |
| account | — | 登录账号，唯一 |
| display_name | — | 显示名 |
| password_hash | — | PBKDF2 哈希 |
| email / phone | 空 | 联系方式 |
| global_role | normal | super_admin / normal |
| affiliation | internal | internal / external |
| main_level | 2 | 0 外部 1 实习 2 员工 3 组长 4 经理 5 CEO 6 董事长 |
| sub_rank | 1 | 主级内次档 1~3 |
| points | 0 | 主服务点数 |
| appointed_by | 空 | 任命人 uid |
| status | enabled | enabled / disabled |
| avatar | 空 | 头像文件名（存 res/avatars/） |
| created_at / updated_at | 空 | |

**refresh_tokens** — 刷新令牌（存 SHA-256 哈希，主键 id）

| 列 | 默认 |
|----|------|
| id / user_id / token_hash / expires_at / revoked(0) / created_at |

**login_attempts**（主键 user_id）— 登录失败锁定

| 列 | 默认 |
|----|------|
| user_id / fail_count(0) / locked_until(空) / updated_at(空) |

**access_tokens** — 脚本 / FETCH API 访问令牌

| 列 | 默认 |
|----|------|
| id / user_id / token_hash / name(空) / scopes(all) / expires_at(空) / revoked(0) / created_at(空) |

**audit_logs** — 审计时间线

| 列 | 默认 |
|----|------|
| id / actor(空) / action / entity(空) / entity_id(空) / detail(空) / ip(空) / created_at(空) |

**departments**（唯一键 name）

| 列 | 默认 |
|----|------|
| id / parent_id(0) / name / description(空) / created_by / created_at(空) |

**department_managers**（唯一键 dept_id,mgr_level）— 多级管理员

| 列 | 默认 |
|----|------|
| dept_id / user_id / mgr_level(1) / created_at(空) |

**department_members**（唯一键 dept_id,user_id）

| 列 | 默认 |
|----|------|
| dept_id / user_id / created_at(空) |

### 7.2 邮件 / 联系

**mails** — 内部邮件

| 列 | 默认 |
|----|------|
| id / from_user / to_user / subject / body(空) / folder(0) / state(inbox) / is_read(0) / created_at(空) |

**contact_messages** — 公开主页「联系我们」留言

| 列 | 默认 |
|----|------|
| id / name / contact / subject(空) / content / status(new) / created_at(空) |

### 7.3 服务管理 / 网络网关 / 站点

**system_services**（唯一键 name）— Web 上传的可执行服务

| 列 | 默认 |
|----|------|
| id / name / description(空) / file_name / file_key / exec_cmd / uploader_id / approver_id(空) / status(pending) / run_pid(0) / created_at(空) / approved_at(空) |

端口**不存此表**，统一走 `config.conf` 的 `http.stock_port` / `http.language_port` / `http.meal_port`。

**service_logs** — 服务启停日志

| 列 | 默认 |
|----|------|
| id / service_id / actor_id(空) / action / detail(空) / created_at(空) |

**network_sites**（唯一键 name、bind,port）— 自研网关监听站点

| 列 | 默认 |
|----|------|
| id / name / type(api) / bind(0.0.0.0) / port(80) / root_path(空) / spa(0) / target(空) / enabled(1) / created_at(空) / updated_at(空) |

**showcase_items** — 主页产品展示

| 列 | 默认 |
|----|------|
| id / title / intro(空) / detail(空) / sort(0) / enabled(1) / image_key(空) / image_name(空) / images(空) / attach_key(空) / attach_name(空) / attach_size(0) / created_at(空) / updated_at(空) |

**third_services** — 主页第三方服务入口

| 列 | 默认 |
|----|------|
| id / name / description(空) / sort(0) / enabled(1) / external_url(空) / created_at(空) / updated_at(空) |

**site_config**（唯一键 k）— 站点键值配置

| 列 | 默认 |
|----|------|
| k / v(空) / updated_at(空) |

**firewall_ports**（唯一键 port）— 防火墙端口规则

| 列 | 默认 |
|----|------|
| id / port / name / description(空) / enabled(0) / created_at(空) / updated_at(空) |

### 7.4 即时沟通 / Squad

**chat_channels**

| 列 | 默认 |
|----|------|
| id / name / kind(group) / owner_id / created_at(空) |

**chat_members**（唯一键 channel_id,user_id）

| 列 | 默认 |
|----|------|
| channel_id / user_id / created_at(空) |

**chat_messages**

| 列 | 默认 |
|----|------|
| id / channel_id / sender_id / content / created_at(空) |

**meetings**（唯一键 room_no）

| 列 | 默认 |
|----|------|
| id / room_no / name(空) / host_id / status(open) / created_at(空) |

**meeting_members**（唯一键 meeting_id,user_id）

| 列 | 默认 |
|----|------|
| meeting_id / user_id / created_at(空) |

**squads**（唯一键 code）

| 列 | 默认 |
|----|------|
| id / code / title / description(空) / host_id / status(open) / created_at(空) |

**squad_members**（唯一键 squad_id,user_id）

| 列 | 默认 |
|----|------|
| squad_id / user_id / created_at(空) |