# EVANG 项目代码规则与风格

> 本文档统一约束整个项目的目录、命名、编码、脚本、文档风格。所有子项目必须遵守。

---

## 1. 目录结构

```
f:/evwang/
├── src/                所有源码
│   ├── backend/        后端服务（C++20）
│   │   ├── server/         主服务 main_server（统一网络入口）
│   │   ├── stock_server/   股票行情服务 :8000
│   │   ├── language_server/语言学习服务 :8001
│   │   ├── meal_server/    餐品服务 :8002
│   │   ├── lead_server/    获客用量服务 :8003
│   │   ├── llm_server/     AI 网关服务 :8004
│   │   ├── chess_server/   五子棋服务 :8005
│   │   └── video_server/   视频点播服务 :8006
│   ├── frontend/       前端应用
│   │   ├── assistant/      PC 助手（Qt6 桌面工具集）
│   │   ├── factory-com/   工厂通讯（uni-app）
│   │   └── leadapp/       获客 Agent（Python tkinter + Playwright）
│   └── kernel/         W 语言生态（源码不在本检出，独立仓库）
│       ├── compiler/    W 语言编译器（C++ 种子 → 纯 W 自举）
│       ├── os/          WOS 操作系统内核（W 实现）
│       ├── wdb/         W 语言调试器（CDB 对标）
│       └── wit/          W 版 git（对象格式兼容）
├── script/              构建/部署脚本
│   ├── backend/
│   ├── frontend/
│   └── kernel/
├── doc/                所有项目文档（一个项目一份 .md）
├── output/             编译产物统一输出（gitignore）
├── res/                静态资源（图片、模板等）
├── .vscode/
│   └── tasks.json      VSCode 任务配置（与 script/ 1:1 对应）
└── PROJECT_RULES.md    本文档
```

**规则：**
- 源码只放 `src/`，不在项目目录内放 README/MD 文档
- 文档统一放 `doc/`，一个项目一份
- 编译产物统一归集 `output/`，按项目分层
- 脚本平铺在 `script/` 对应子目录，不嵌套

---

## 2. 命名规范

### 2.1 脚本命名
| 类型 | 命名模式 | 示例 |
|------|----------|------|
| 后端编译 | `back_{项目}_build.sh` | `back_server_build.sh` |
| 后端部署 | `back_{项目}_install.sh` | `back_server_install.sh` |
| 前端编译 | `front_{项目}_build.sh` | `front_web_build.sh` |
| 内核脚本 | `kernel_{项目}_build.ps1` | `kernel_assemble_build.ps1` |

### 2.2 VSCode 任务
- `label` 格式：`大类/脚本名`（不带后缀）
- 大类：`kernel`、`backend`、`frontend`、`build`
- 与 script/ 下的脚本 1:1 对应，不创建多余任务
- `command` 统一用 Git Bash：`C:/Program Files/Git/bin/bash.exe`

### 2.3 代码文件
- C++：`snake_case.cpp` / `snake_case.h`，类名 `PascalCase`
- Python：`snake_case.py`，函数 `snake_case`，类 `PascalCase`
- Vue/JS：组件 `PascalCase.vue`，工具函数 `camelCase.js`

---

## 3. 编码风格

### 3.1 C++（后端主服务 / 子服务 / Qt）
- 标准：**C++20**，CMake 构建
- 头文件保护：`#pragma once`
- 命名空间：`evwang::`
- 第三方库：只允许 `nlohmann/json`（header-only，放 `third_party/`）
- HTTP 层：自研 router + server，不引入 nginx
- 数据库：自研单文件表引擎（`db/main/*.tbl`），不引入 MySQL/SQLite
- 鉴权：JWT + PBKDF2，密钥从 `config.conf` 读

### 3.2 Python（leadapp）
- 标准：**Python 3.12+**（不支持 3.14，greenlet 无预编译包）
- Web：FastAPI + Uvicorn，Jinja2 服务端渲染
- 依赖：固定版本号，写进 `requirements.txt`
- 浏览器自动化：Playwright，全局单例 Chromium
- B站爬虫：直接调官方 API + WBI 签名，不走浏览器
- 不造假、不 mock，无数据就返回空

### 3.3 Vue3 / Web 前端
- 构建：Vite + Element Plus
- 路由：hash 模式
- 别名：`@` → `src/`
- 产物：`dist/`，由主服务静态托管

### 3.4 Qt6（PC 助手）
- 跨平台：Windows / Linux / macOS 三端适配
- 功能 Tab：一个功能一个 `xxx_tab.cpp/h`
- 构建：CMake + Qt6，不引入 QMake

---

## 4. 脚本风格

所有 shell 脚本统一格式：

```bash
#!/usr/bin/env bash
# 功能说明（一行）
# 最终产物: output/xxx
# 依赖: cmake / g++ / node
# 用法: bash script/xxx.sh
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
# ... 逻辑
# 产物复制到 output/
# 清理中间产物（build/、dist/、__pycache__ 等）
```

**规则：**
- 开头必须 `set -euo pipefail`
- 路径用变量，不硬编码
- 依赖检查：缺命令直接报错退出
- 构建完清理中间目录，只留产物到 `output/`

---

## 5. 文档风格

### 5.1 doc/ 目录
- 一个项目一份 `.md`，命名：`backend-xxx.md` / `frontend-xxx.md` / `kernel-xxx.md`
- 总览入口：`doc/README.md`，含目录树、项目简介、脚本表、文档表
- 每份文档结构：技术栈 / 目录结构 / 功能说明 / 本地运行 / 已知限制

### 5.2 代码注释
- 不写无意义注释（如 `// 定义变量`）
- 只写：为什么这么做、注意事项、坑点
- 脚本头部必须写功能说明

---

## 6. 部署规则

- 单根目录部署（默认 `/home/user/data`）
- 二进制、前端、配置、数据库、资源全部收拢在同一根目录下
- `systemd` 只托管主服务 `main_server`
- 子服务（stock/language/meal/leadapp）通过 Web「服务管理」上传后 daemon 启动
- 子服务自动读主服务 `config.conf` 的端口与密钥，命令行留空即可

---

## 7. 禁止事项

1. **禁止**在 `src/` 子目录内放 README/MD 文档（统一放 `doc/`）
2. **禁止**引入新的数据库（MySQL/SQLite/Redis），只用自研表引擎
3. **禁止**引入新的 Web 框架（nginx/Express/Django），主服务 HTTP 自研
4. **禁止** mock 数据，无数据就返回空
5. **禁止**在 tasks.json 里写与 script/ 不对应的任务
6. **禁止**硬编码绝对路径，脚本内路径全部用变量推导
7. **禁止**提交 `node_modules/`、`__pycache__/`、`build/`、`dist/` 等中间产物