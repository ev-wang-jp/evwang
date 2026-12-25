# EVANG 项目总览

一体化协作与研发平台：后端（`main_server`，C++20）提供统一网络入口与全业务 API，
股票行情（`stock_server`）、语言学习（`language_server`）、餐品（`meal_server`）、
获客用量（`lead_server`）、AI 网关（`llm_server`）、五子棋（`chess_server`）、
视频点播（`video_server`）共 7 个子服务从主服务摘出单独部署，Web 前端托管其后，
PC 助手与 W 内核生态作为配套。所有代码位于 `src/`。

```
src/
├── backend/server          EVANG 主服务（C++20 / CMake）→ main_server
├── backend/stock_server    独立股票行情 + 量化表框架（新浪代理，自行建表）→ stock_server :8000
├── backend/language_server 独立语言学习服务（词库 / 积分 / 排名，自行建表）→ language_server :8001
├── backend/meal_server     独立餐品服务（菜品 / 做法步骤 / 点击热度）→ meal_server :8002
├── backend/lead_server     独立获客用量服务（额度扣减，与 leadapp 配套）→ lead_server :8003
├── backend/llm_server      独立 AI 网关（透传 DeepSeek，密钥只存服务端）→ llm_server :8004
├── backend/chess_server    独立五子棋服务（15x15 棋盘 + AI）→ chess_server :8005
├── backend/video_server    独立视频点播服务（HTTP Range + 防下载）→ video_server :8006
├── frontend/assistant      PC 助手（Qt6 桌面工具集，12 个一级页 + 数十二级 Tab）
├── frontend/factory-com    工厂通讯（uni-app 单工程：管理员 H5 上位机 + 安卓客户端 App）
└── frontend/leadapp        获客查询 Agent（Python tkinter GUI + Playwright）
```

> 以下子项目在文档体系中有完整设计，但**源码未包含在本检出中**（独立仓库或计划中）：
> `frontend/web`（Vue3 管理端）、`kernel/compiler`（W 编译器）、`kernel/os`（WOS）、
> `kernel/wdb`（W 调试器）、`kernel/wit`（W 版 git）。相关设计文档见文末项目文档表。

## 各项目简介

- **backend/server**：一体化主服务后端，自研 HTTP/路由 + 静态托管（替代 nginx）。
  覆盖鉴权(JWT/PBKDF2)、Git 托管、工单/PR/发布、项目/部门/用户管理（多级职级）、
  内部邮件、短信、工作量、门面内容、Squad、网络反代/防火墙、获客线索、Assistant 等模块。
  数据存自研单文件表引擎（单根目录 `db/main/*.tbl`，24 张表），启动时程序化建表。

- **backend/stock_server**：股票独立服务，转发新浪实时行情，预定义量化交易 6 张表
  （行情快照、K 线、策略、持仓、交易等），后续量化功能直接在表结构上扩展。
  不连接主服务数据库，仅共享 `jwt_secret` 自行鉴权。

- **backend/language_server**：语言独立服务，内置英语基础 / 日语 N5 词库，
  支持 10 选项测试、学习进度追踪、全用户积分排名。点数独立统计。
  不连接主服务数据库，仅共享 `jwt_secret` 自行鉴权。

- **backend/meal_server**：餐品独立服务（「吃了么」），内置 6 道默认菜品，
  支持菜品上传（做法为可增删的步骤列表，按换行存储）、分类筛选、热度点击计数。
  不连接主服务数据库，仅共享 `jwt_secret` 自行鉴权。

- **backend/lead_server**：获客用量独立服务，管理 leadapp 的抓取额度（首次免费、后续收费）。
  每次抓取前 `POST /api/v1/leadgen/quota/consume` 扣减额度，不足时拦截。
  不连接主服务数据库，仅共享 `jwt_secret` 自行鉴权。

- **backend/llm_server**：AI 网关独立服务，统一透传 DeepSeek 等大模型。
  **密钥只存服务端**，客户端只发 `{provider, model, messages, source}`；
  `source=leadapp` 表示已在 lead_server 付过费，此处免费。不连接主服务数据库。

- **backend/chess_server**：五子棋独立服务，内存中 15×15 棋盘 + 简化 AI（评分法）。
  玩家执黑先行，AI 执白自动落子，五子连珠判定胜负。不连接主服务数据库。

- **backend/video_server**：视频点播独立服务，扫描视频目录、提供 HTTP Range 流式播放。
  防下载保护：强制 Range 头 + 一次性 JWT 播放凭证（5 分钟过期）+ URL 不暴露真实文件名。
  扣费逻辑在主服务侧（扣用户点数 + 写 points_log），不连接主服务数据库。

- **frontend/assistant**：Qt6 跨平台桌面工具集：系统信息/进程/软件分析、网络诊断
  抓包、SSH/SFTP 远程、数据库、AI 聊天、股市行情、英雄联盟辅助等数十个 Tab。

- **frontend/factory-com**：工厂通讯（纯局域网点对点）。同一 uni-app 工程通过
  条件编译产出管理员端（H5，PC 上位机界面）与安卓客户端（App，外接 TF 卡优先写入）。
  `host/server.js`（Node 零依赖，位于工程内）作为上位机宿主：TCP/WS 中转、UDP 广播
  发现、上下线管理、历史回放、存储卡默认值下发。不依赖后端鉴权体系。

- **frontend/leadapp**：获客查询 Agent（Python tkinter 桌面 GUI）。多平台线索抓取：
  B站走官方 API + WBI 签名，抖音/快手/小红书用 Playwright 浏览器自动化。
  后端鉴权（手机号 + 短信验证码）、用量扣减、AI 线索提取（DeepSeek）全部走主服务透传，
  本地不持有任何密钥。直接 `python app.py` 弹出 GUI 窗口。

> 以下 kernel/ 子项目**源码未包含在本检出中**（独立仓库），描述为设计文档快照。

- **kernel/compiler**：W 系统级语言编译器。C++ 种子实现 → 编译 `src_w/frontend/parser.w`
  得纯 W 版 → 自举固定点校验，产物 `output/kernel/wlang_bootstrap.exe`；
  统一平铺标准库（21 个 .w + 1 个跨平台 C shim，无 linux/win32/native 子目录）；
  已支持**内存安全**（边界+空指针+unsafe 块）、**保守式标记清除 GC**、
  **异常**（setjmp/longjmp + 错误码系统）、**并发**（goroutine + channel + mutex + WaitGroup）。

- **kernel/os**：W 语言实现的操作系统内核，`kstart.w` 为入口，
  含进程/调度、块 I/O 与 EXT2 文件系统、网络。由 wlang `-native` 编译为 `kernel.bin`。

- **kernel/wdb**：CDB 对标调试器，W 语言实现、跨平台（Win32 Debug API / Linux ptrace
  下沉到 C shim，W 层不感知平台）。命令集对标 CDB（bp/u/r/db/g/t/k/x 全套 40+ 命令）。
  W 层 + 双平台 shim（Win32/Linux）均已实现，编译器就绪后即可编译运行。

- **kernel/wit**：纯 W 实现的分布式版本控制系统，对象格式与 git 兼容（SHA1 内容寻址
  + zlib 压缩对象），远程互操作走 HTTP smart protocol。当前本地闭环（init/add/commit/log/
  diff/status/branch/checkout）已完成；clone 命令已分派、info/refs 握手已通，
  packfile 解析器已写出但尚未接入（delta 对象暂不解码），push/pull 待 clone 落地后开。

- **kernel/wsql**：用 W 语言实现的 SQL 数据库引擎，对标 MySQL。源码在本检出 `src/kernel/wsql/`。
  当前为骨架立项阶段（P0）：仅 REPL 占位 + 构建脚本，lexer/parser/storage/btree 全部 TODO。
  目标分期 P1 词法语法 → P2 存储闭环 → P3 B+ 树索引 → P4 TCP 服务 → P5 优化器 → P6 事务。

### 内核项目工业级完成度对照（2026-12 实测）

> 代码规模为 `src/kernel/` 实测行数；完成度为对照工业级对标对象的主观评估。
> **2026-12-25 MSVC 实测**：真实打通了工具链（cl.exe 19.44 + cmake 3.30.8），
> 构建出 `wlang_bootstrap.exe`（110MB）和 C++ 种子编译器 `wlang_win.exe`（635KB）。
> 但实测暴露：**wlang_bootstrap.exe 卡死不能编译任何 W 文件**；**种子编译器不产 .obj**，
> wdb 的 C shim 链接流程跑不通。"写完没跑过"比功能缺失更致命。

| 项目 | 对标 | 实测规模 | 编译产物 | 完成度 | 一句话定位 |
|------|------|---------|---------|--------|-----------|
| compiler (wlang) | GCC / LLVM | C++种子 10,923 + W自举 3,118 + stdlib 2,815 ≈ 1.69 万行 | 种子编译器 635KB 可用；bootstrap 110MB 卡死 | **~25%** | 种子编译器能编译 W 代码；但自举产物卡死、SSA IR 是死路径、不产 .obj |
| os (WOS) | Linux 内核 | 内核 7,448 + 用户态 1,691 ≈ 9,139 行 | 未编译（依赖 bootstrap） | **~15%** | 比 xv6 强（有 GUI/网络/SMP 唤醒）；真抢占调度/SMP 对称/完备 VM 全缺；编译验证未跑 |
| wdb | CDB / WinDbg / GDB | W 2,587 + C shim 527 ≈ 3,114 行 | W 代码编译通过；shim 链接不通 | **~20%** | CDB 命令表面齐全（.sym/.line 自动加载已加）；但 wdb.exe 完整产物未产出，从未跑过真实会话 |
| wit | Git | 1,835 行 | 未编译 | **~12%** | 本地 git 闭环（SHA1+暂存+提交+历史）是真的；zlib 不解压 → 读不了真实 git 仓库 |
| wsql | MySQL 8.0 | 50 行（REPL 占位） | 未编译 | **~0%** | 骨架立项，lexer/parser/storage/btree 全部 TODO |

体感参照：GCC ≈ 1500 万行、Linux ≈ 3500 万行、Git ≈ 15 万行、GDB ≈ 100 万行、MySQL ≈ 300 万行。
全部内核代码加起来 ≈ 3.1 万行，属"玩具/原型"量级，与工业级是数量级差距。
**关键瓶颈**：wlang_bootstrap.exe 卡死（parser.w 深层 bug）、种子编译器不产 .obj（wdb shim 链接流程不通）。

## 构建与部署（script/）

全部脚本平铺于 `script/`，每项目一个编译脚本，主服务另配一个安装脚本
（运行即删旧服务 → 装新主服务 + 前端，数据目录保留不动）。
编译产物统一归集到根目录 `output/`（按项目分层）：

```
output/
├── backend/{main_server,stock_server,language_server,meal_server,
│           lead_server,llm_server,chess_server,video_server}  后端可执行
├── frontend/
│   ├── assistant/          PC 助手（含 tools/）
│   ├── factory-com/        工厂通讯（h5/ 管理端静态页 + app/ 安卓客户端资源包）
│   └── leadapp/            获客 Agent（Python tkinter 源码）
└── kernel/                 W 内核生态产物（源码不在本检出，独立仓库构建）
    ├── wlang_bootstrap.exe  W 自举编译器（110MB x86_64 PE）
    ├── os/kernel.bin         WOS 内核映像
    ├── os/wosa.iso          WOS 可引导光盘映像（El Torito，纯 Python 生成）
    ├── wdb/wdb.exe           W 调试器
    ├── wit/wit.exe           W 版 git
    └── wsql/wsql.exe         W SQL 引擎（骨架）
```

| 脚本 | 用途 | 最终产物 |
|------|------|----------|
| `back_all_build.sh` | **全量编译所有 8 个后端服务**（一键产出） | `output/backend/` |
| `back_server_build.sh` | 编译主服务 main_server | `output/backend/main_server` |
| `back_server_install.sh` | 主服务安装（运行即重装：删旧二进制 → 装新主服务 + 前端） | 部署到单根目录 |
| `back_server_uninstall.sh` | 主服务卸载（删 systemd 单元 / 二进制 / 前端，保留数据） | — |
| `back_stock_server_build.sh` | 单独编译股票服务 | `output/backend/stock_server` |
| `back_language_server_build.sh` | 单独编译语言服务 | `output/backend/language_server` |
| `back_meal_server_build.sh` | 单独编译餐品服务 | `output/backend/meal_server` |
| `back_lead_server_build.sh` | 单独编译获客用量服务 | `output/backend/lead_server` |
| `back_llm_server_build.sh` | 单独编译 AI 网关服务 | `output/backend/llm_server` |
| `back_chess_server_build.sh` | 单独编译五子棋服务 | `output/backend/chess_server` |
| `back_video_server_build.sh` | 单独编译视频点播服务 | `output/backend/video_server` |
| `front_assistant_build.sh` | PC 助手构建（cmake+Qt6，`-e online\|offline`） | `output/frontend/assistant/` |
| `front_factory_build.sh` | 工厂通讯构建（uni-app：H5 管理端 + App 资源包） | `output/frontend/factory-com/` |
| `front_leadapp_build.sh` | 获客 Agent 打包（Python 源码） | `output/frontend/leadapp/` |
| `kernel_assemble_build.ps1` | W 编译器自举构建（Windows：cmake 种子 -> parser.w 自举） | `output/kernel/wlang_bootstrap.exe` |
| `kernel_os_build.ps1` | WOS 内核编译（wlang -native） | `output/kernel/os/kernel.bin` |
| `kernel_wdb_build.ps1` / `.sh` | W 调试器编译（Win/Linux） | `output/kernel/wdb/wdb(.exe)` |
| `kernel_wit_build.ps1` | W 版 git 编译 | `output/kernel/wit/wit.exe` |
| `kernel_wsql_build.ps1` | W SQL 引擎编译 | `output/kernel/wsql/wsql.exe` |
| `config.example.conf` | 后端配置模板（安装时 sed 生成） | — |

> `front_web_build.sh`（Vue3 管理端）对应的 `frontend/web` 源码不在本检出中，脚本保留以备独立仓库接入。

单根目录部署（默认 `/home/user/data`），二进制/前端/配置与
logs、db（main/stock/lang/meal/lead/llm/chess/video）、res（files/videos/softwares/showcases/avatars）数据全部收拢其下。
`systemd` **仅托管 `main_server`**；其余 7 个子服务（stock / language / meal / lead / llm / chess / video）
经 Web「服务管理」上传二进制后以 daemon 启动（详见 [backend-stock.md](backend-stock.md) /
[backend-language.md](backend-language.md) / [backend-meal.md](backend-meal.md) /
[backend-chess.md](backend-chess.md) / [backend-video.md](backend-video.md)）。
**一处配置两端生效**：子服务未显式传 `--port` / `--jwt-secret` 时，
自动从主服务 `config.conf` 读 `http.stock_port` / `http.language_port` / `http.meal_port` /
`http.lead_port` / `http.llm_port` / `http.chess_port` / `http.video_port` / `jwt_secret`，
Web 上传启动命令留空即可对齐。

## 快速开始

```bash
# 1. 编译（全量一键产出 8 个后端二进制）
bash script/backend/back_all_build.sh Release
#    -> output/backend/{main_server,stock_server,language_server,meal_server,
#                       lead_server,llm_server,chess_server,video_server}

# 2. 部署主服务（root）
sudo bash script/backend/back_server_install.sh --data-root /home/user/data
#    -> 删旧二进制 -> 装新主服务 + 前端 + 配 systemd + 启动
#    -> 浏览器访问 http://服务器IP

# 3. 部署子服务（按需）
#    打开 Web「服务管理」页，上传所需子服务二进制，
#    启动命令留空，点「启动」即可（自动读 config.conf 的端口与密钥）
```

## 项目文档

所有项目文档统一存放于本 `doc/` 目录，项目源码目录内不再放置文档。
**一个项目一份文档**：

| 文档 | 项目 | 核心内容 |
|------|------|------|
| [backend-main.md](backend-main.md) | 主服务 main_server | 架构 / 部署 / 编码约定 / 完整 API / 24 张表设计 |
| [backend-stock.md](backend-stock.md) | 股票服务 stock_server | 架构 / 编码约定 / 6 张量化表模子 / 接口 |
| [backend-language.md](backend-language.md) | 语言服务 language_server | 架构 / 编码约定 / 4 张业务表 / 接口 |
| [backend-meal.md](backend-meal.md) | 餐品服务 meal_server | 架构 / 编码约定 / 3 张业务表 / 接口 |
| [backend-chess.md](backend-chess.md) | 五子棋服务 chess_server | 15×15 棋盘 / AI / 接口 |
| [backend-video.md](backend-video.md) | 视频点播服务 video_server | Range 流 / 防下载保护 / 扣费 |
| [frontend-assistant.md](frontend-assistant.md) | PC 助手 | 构建 / 依赖 / 功能 Tab / 联调 |
| [frontend-factory-com.md](frontend-factory-com.md) | 工厂通讯 | 架构 / 构建 / 存储卡 / 协议 |
| [frontend-leadapp.md](frontend-leadapp.md) | 获客查询 Agent | 技术栈 / 爬虫实现 / 流程 / 本地运行 |
| [kernel-assemble.md](kernel-assemble.md) | W 编译器 | 自举构建 / 语言规范 / 裸机能力 |
| [kernel-os.md](kernel-os.md) | WOS 内核 | 模块分层 / 启动流程 / 兼容度 |
| [kernel-wdb.md](kernel-wdb.md) | W 调试器 | 架构分层 / 40+ CDB 命令 / 跨平台抽象 / 编译器需求 |
| [kernel-wit.md](kernel-wit.md) | wit 版本控制 | 命令 / 对象格式 / git 互操作 / 对 W 语言的需求 |
| [kernel-wsql.md](kernel-wsql.md) | wsql SQL 引擎 | 对标 MySQL / 分层架构 / 受 W 约束的取舍 / 路线图 |