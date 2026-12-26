# PC 助手（使用方法）

`src/frontend/assistant` 是基于 **Qt6 / C++17 / CMake** 的跨平台桌面工具集
（Windows / macOS / Linux），主窗口为 12 个功能 Tab。集成系统信息、网络诊断、
进程管理、远程操控（SSH 终端）、远程传输（SFTP）、软件分析、股市行情、AI 聊天、
数据库、在线协作，以及数十个面向开发与运维的快捷小工具。业务数据（AI、股市、
聊天/视频）统一经后端 `main_server` 代理，本地不存任何第三方密钥。

## 目录

- [构建方式](#构建方式)
- [运行依赖](#运行依赖)
- [配置存储](#配置存储)
- [功能总览](#功能总览)
  - [系统 Tab](#系统-tab)
  - [远程 Tab](#远程-tab)
  - [分析 Tab](#分析-tab)
  - [文件 Tab](#文件-tab)
  - [黑客 Tab](#黑客-tab)
  - [沟通（聊天 / 视频） Tab](#沟通聊天--视频-tab)
  - [服务管理 Tab](#服务管理-tab)
  - [AI Tab](#ai-tab)
  - [数据库 Tab](#数据库-tab)
  - [工具 Tab](#工具-tab)
  - [娱乐（股市 / 语言 / 游戏） Tab](#娱乐股市--语言--游戏-tab)
- [登录与后端联调](#登录与后端联调)
- [全局快捷功能](#全局快捷功能)
- [项目结构](#项目结构)
- [常见问题](#常见问题)

---

## 构建方式

```bash
# 需要 Qt6（Widgets/Network/SerialPort/Sql/Multimedia/MultimediaWidgets）
bash script/frontend/front_assistant_build.sh            # 默认 online 版
bash script/frontend/front_assistant_build.sh -e offline # 离线版（内网部署）
# 产物 → output/frontend/assistant/（含 assistant(.exe) 与 tools/）
```

**Windows（MSVC + Qt6 msvc 套件，推荐）：**

- VSCode UI 一键打包：`终端 → 运行任务 → frontend/assistant打包`（或用 `Ctrl+Shift+B` 运行默认构建任务）。
- 等价命令行：

```bat
script\frontend\front_assistant_build_msvc.bat
```

- 该脚本自动完成：MSVC x64 环境初始化 → CMake/Ninja 编译（Release/online）→ `windeployqt` 部署 Qt 运行库与全部插件 → 拷贝 `tools/` → 清理中间目录。产物同样落在 `output/frontend/assistant/`，但为**可直接分发运行的完整软件包**（含 Qt6*.dll、platforms/ 等插件目录、`vc_redist.x64.exe`）。

等效 CMake 命令（已配置 MSVC2022 / Qt 6.9.3 示例）：

```bash
cmake -S . -B build -G "NMake Makefiles"  # 或在 IDE 中选择 Qt6 MSVC 套件
cmake --build build
```

- 依赖：`find_package(Qt6 REQUIRED COMPONENTS Widgets Network)`
- Windows 平台额外链接 `iphlpapi`、`psapi`、`dbghelp`；动态调试 / 抓包仅 Windows 可用。
- 数据库 Tab 依赖系统已安装的 Qt SQL 驱动（MySQL / PostgreSQL / ODBC / Oracle），SQLite 内置无需外装。
- 跨平台：`platform/` 下按操作系统选择实现文件（Windows / macOS / Linux）。

---

## 运行依赖

- **Qt6** Runtime（Widgets、Network 模块）。
- 远控 / 远传依赖系统自带的 SSH 客户端：`ssh`、`scp`、`sftp`。
  - Windows 10+ 已内置这些命令，无需额外安装；
  - Linux 需安装 `openssh-client`；
  - 密码登录不再依赖 `sshpass`，改用 OpenSSH 的 **`SSH_ASKPASS`** 免交互机制：
    - **Windows**：随程序一同编译输出的 `sshaskpass.exe`（与 `assistant.exe` 同目录）负责回填密码，无需额外安装任何工具；
    - **Linux**：仍可在系统安装 `sshpass`（`sudo apt install sshpass`）作为兜底；
    - 密钥认证：填写私钥路径即可，密钥留空时使用系统默认密钥 / ssh-agent。
- 网络测试（Ping / 路由追踪）与 API 测试使用 Qt 网络栈与系统 `ping`、`tracert` 命令。
- 股市行情与 AI 聊天需要联网访问公开接口。

---

## 配置存储

**本项目不使用任何本地配置文件。** 所有应用级配置统一经 `QSettings`（Windows 上为注册表 `HKEY_CURRENT_USER\Software\assistant\assistant`）持久化，组件在 `common/appsettings.{h,cpp}` 中集中管理，并提供跨 Tab 的配置变化信号广播。

当前管理的配置项：

| 分组 | 键 | 说明 |
| --- | --- | --- |
| 定时器 | `timer/stock` | 股市行情自动刷新开关 |
| 定时器 | `timer/process` | 进程 CPU 占用自动刷新开关 |
| 定时器 | `timer/serial` | 串口端口自动刷新开关 |
| 定时器 | `timer/logtail` | 日志 Tail 实时跟随开关 |
| 定时器 | `timer/colorpicker` | 屏幕取色实时抓屏开关 |
| AI | `ai/model` | 当前选中的 AI 模型名 |
| 远程 | `remote/defaultuser` | 登录页默认用户名 |
| 远程 | `remote/defaultport` | 登录页默认端口 |
| 沟通 | `chat/autoscroll` | 新消息自动滚动到底部 |
| 沟通 | `video/autocam` | 进入直播自动开启摄像头 |
| 沟通 | `video/automic` | 进入直播自动开启麦克风 |
| 娱乐 | `stock/server` | 股市行情服务器地址 |
| 娱乐 | `game/loldir` | 英雄联盟客户端目录 |
| 娱乐 | `game/autostart` | 启动时自动拉起客户端 |

- 「设置」页已按主界面大 tab 顺序（用户 / 系统 / 远程 / 文件 / 沟通 / 智能体 / 工具 / 娱乐）分组展示上述配置项；关闭各定时器开关可显著降低闲置时的 CPU / 网络占用。
- **AI 相关业务已上移服务端**：本地配置仅保留 `ai/model`（模型名），`ai/apikey`、`ai/endpoint` 不再在本地持久化。
  模型名 → 供应商的映射保留在 `AppSettings::providerForModel()`；第三方接口地址与 API Key 统一配置在
  evwang 后端（`assistant` 配置段），客户端只发 `{provider, model, messages}` 到 `POST /api/v1/assistant/ai/chat`，
  由后端代理转发并回传流式结果。本地不再持有任何第三方密钥。
- 远程连接记录（远控 / 远传）同样保存在注册表（`remote/ctrl/*`、`remote/sftp/*`），而非配置文件。

另：`assistant_crash.log` 为运行时**日志**文件（程序崩溃时写入堆栈），属于排障日志而非配置，不参与设置持久化。

---

## 功能总览

主窗口为标签页结构，从上到下依次为共 12 个一级页：

```
┌────┬────┬────┬────┬────┬────┬────┬────┬────┬────┬────┬────┐
│用户│系统│远程│分析│文件│黑客│沟通│服务│ AI │数据库│工具│娱乐│
└────┴────┴────┴────┴────┴────┴────┴────┴────┴────┴────┴────┘
```

「远程」为二级页（远控 / 远传），「文件」集中 md / 图片 / 音频 / 十六进制 / 富文本 / 文件对比，
「黑客」为网络测试 + 抓包，「沟通」含「聊天」「视频会议」，
「娱乐」含「股市」「语言」「游戏」，其中「游戏」下再含「英雄联盟」等二级页。

### 系统 Tab

系统 Tab 内嵌三个页：

- **系统报告**：操作系统、主机名、架构；CPU 型号、物理 / 逻辑核心数、频率、插槽、厂商；内存（总量、空闲、虚拟内存）；BIOS / 主板信息；磁盘列表；GPU 名称与驱动版本；网卡基本信息；支持一键导出报告。
- **网络**：见下。
- **进程**：见下。

#### 网络（NetworkTab）

1. **适配器信息**：列出所有网卡，包含描述、MAC、IPv4 / IPv6、子网掩码、网关、DNS、类型、状态、DHCP、MTU、链路速率等。
2. **HTTP 客户端**（对标 Postman）：
   - 支持 GET / POST / PUT / DELETE / PATCH / HEAD / OPTIONS；
   - 可配置 Params、Headers、Body（none / JSON / form-data / x-www-form-urlencoded），JSON 支持一键格式化；
   - 展示状态、耗时、返回体积、响应头与响应体；请求历史自动保存。
3. **网络诊断（DiagTab）**：网络诊断聚合台，含 DNS 解析、Ping、路由追踪、TLS 证书信息等。
4. **抓包 / 流量（PacketTab）**：Windows 上实时连接监控（`iphlpapi`）+ `netsh trace` 抓包。

#### 进程（ProcessTab）

- 进程列表：PID、名称、CPU、内存、线程数、优先级、位数、句柄数、会话 ID 等。
- **CPU 占用 TOP10**：定时刷新展示占用最高的前 10 个进程。
- **导出表格 (CSV)**：将当前进程列表导出为 CSV。

---

### 远程 Tab

「远程」采用**统一登录页 + 双栏工作区**的两级结构（内部以 `QStackedWidget` 切换）：

#### 登录页

- 居中登录表单：主机 / 端口 / 用户 / 认证方式（密码登录或密钥登录二选一）；
  - **密码登录**：填写密码，密码经 `SSH_ASKPASS` 辅助程序回填（见[运行依赖](#运行依赖)）；
  - **密钥登录**：填写私钥路径（可「浏览…」选择），留空时使用系统默认密钥 / ssh-agent；
- 右侧**登录历史**面板：`用户@主机:端口`，自动去重前插，双击填入、单击选中；
- 点击「连接」后同时连接远控与远传，登录成功后切换到工作区。

#### 工作区（登录成功后才显示）

登录成功后隐藏登录表单与历史记录，仅保留**左远控 / 右远传**双栏：

- **远控（RemoteCtrlTab）—— 仿 Xshell 持久 SSH 终端**：
  - 嵌入模式下隐藏连接记录与主机 / 用户 / 端口 / 密码参数行，**左侧直接是命令终端**；
  - **终端内联输入**：直接在终端文本区内输入命令（Xshell 风格）：
    - 本地回显、退格编辑、复制粘贴；
    - 回车发送命令，命令与结果由远端 shell 统一回显；
    - 远端输出不会打断正在输入的命令；
    - 使用 `-tt` 分配伪终端，得到可交互的远端 shell。
- **远传（RemoteTransferTab）—— 仿 Xftp 左右双栏**：
  - 嵌入模式下隐藏连接记录与参数行，**右侧直接是本地 / 远程文件映射**；
  - 本地基于 `QFileSystemModel`；
  - 远程目录支持 `↑` 上一级、`刷新`，或手动输入路径回车立即刷新，双击远程项进入目录；
  - 底部提供「⬆ 上传选中」「⬇ 下载选中」，基于 `scp` / `sftp`。

顶部工具条提供「← 返回登录」与当前连接信息，可随时返回登录页重连其他主机。

---

### 分析 Tab

初始**只显示一个居中的拖放区**，把文件拖进去后自动分类，再切换到结果页（内部以 `QStackedWidget` 双页切换）：

- **第 0 页 · 拖放区**：初始唯一可见，提示「把文件拖到这里，自动识别 可执行文件 / 静态资源文件」。
- **第 1 页 · 分析结果**：拖入后按文件类型自动判断并动态展示：
  - **可执行文件（PE）**：显示导出工具条 + 「文本分析」+「控制流图」两个页；
    - 解析 DOS/NT 头、节区表，识别常见壳（TVM / UPX 等），含 PE 签名校验；
    - 「控制流图」页展示反汇编函数控制流图（`PEGraph` / `ControlFlowWidget`）。
  - **资源文件（非 PE）**：**仅显示「文本分析」页**，展示文件类型 / 架构（魔数识别）等元信息，**不显示控制流图与导出工具条**。

- **动态（DebuggerTab，仅 Windows）**：附加到正在运行的进程，通过 Windows Debug API 捕获调试事件，提供附加/分离、继续运行、单步、读写内存、软件断点（0xCC）等功能；附自绘控制流图（`PEGraph`）。

---

### 文件 Tab

「文件」集中处理文档与媒体文件，内嵌六个子页：

- **Markdown `MdToolTab`**：编辑 + 实时预览
- **图片处理 `ImageTab`**：简单编辑、格式转换等
- **音频处理 `AudioTab`**
- **十六进制编辑器 `HexEditorTab`**：虚拟化视图，流畅浏览大文件
- **富文本编辑器 `RichTextTab`**
- **文件比较 `DiffTab`**：文本（行对齐）与二进制（十六进制）两种模式，并排 + 联动滚动（对标 Beyond Compare）

---

### 黑客 Tab

网络测试与抓包聚合页，内嵌两个子页：

- **网络测试 `NetworkTab`**：适配器信息、HTTP 客户端（轻量 Postman）、网络诊断（DNS 解析 / Ping / 路由追踪 / TLS 证书）、端口扫描等。
- **抓包 / 流量 `PacketTab`**：Windows 实时连接监控（`iphlpapi`）+ `netsh trace` 抓包。

---

### 沟通（聊天 / 视频） Tab

两个在线协作页，业务数据经 `LiveService` 对接 **evwang 后端**（`/api/v1/chat/*`、`/api/v1/meeting/*`），
聊天频道 / 消息、会议室 / 成员均在后端落库（幂等建表，全新安装与旧库升级均自动建出）：

- **聊天 `ChatTab`**：**仅支持群聊**，不支持添加联系人 / 单聊。
  - 默认置顶一个固定的「全频道大群」（后端返回，`type=all`）；
  - 可点击「＋ 创建群组」自建小群；
  - 左侧列表区分为「全频道大群」与「── 群组 ──」两类分组；
  - 右侧展示当前群消息，底部输入发送；发送后后端会带回一条虚拟回复。
- **视频会议 `VideoMeetingTab`**：直播 / 会议。
  - 大厅列出所有直播间（名称 + 在线人数），可选中进入，或输入名称创建；
  - **创建房间者自动成为主讲人**；进入会议室后顶部**清晰展示房间号**，并提供**「复制房间号」**按钮一键拷贝到剪贴板；
  - 会议室含主讲人大视频、参会者缩略图 + 底部控制栏；
  - **真实控制本地摄像头与麦克风**（Qt Multimedia）：进入直播间自动打开摄像头画面（铺在「我」缩略图格），「摄像头」按钮开关画面、「麦克风」按钮静音/恢复，关麦/关摄像头按钮变红色提示；
  - **主讲人专属「关闭直播间」**按钮（其余参会者不可见）：销毁直播间并返回大厅；普通参会者用「退出直播间」离开。

前端通过 `common/liveapi.{h,cpp}`（`LiveService`）统一对接后端，
复用鉴权服务同一 `baseUrl`（`auth/server/baseUrl`，默认 `http://127.0.0.1:8080`，生产走 80 反代），
登录成功后会自动携带 Bearer token。

> **登录门控**：聊天 / 视频两个 tab 均**在登录成功后才向后端发起接口请求**；未登录前完全不访问后端，也不开启摄像头 / 麦克风，确保登录前对系统零影响。

---

### 服务管理 Tab

服务 / 计划任务管理：Windows 服务使用 Win32 API，计划任务使用 `schtasks`。可查看、启动、停止、重启等。

---

### AI Tab

接入 **OpenAI 兼容接口**的 AI 聊天（DeepSeek / 通义千问 / 豆包 / 中转等），SSE 流式输出。**业务已上移服务端代理**：

- 顶部**模型选择下拉框**：模型 → 供应商映射内置在 `AppSettings`，仅需选模型；
- **API Key / 接口地址**：统一配置在 evwang 后端（`assistant` 配置段，登录后在服务端读取），**本地注册表不再存放任何第三方密钥**；
- 发送时客户端组装 `{provider, model, stream, messages}`，携带 Bearer 请求 evwang `POST /api/v1/assistant/ai/chat`，由后端代理转发第三方并回传 SSE 流式结果；
- **多会话**：左侧会话列表，可新建 / 切换 / 删除 / 清空，会话自动持久化。
- **极简聊天样式**：使用「用户：xxx / 智能体：xxx」的列表式呈现，无头像、无气泡、无多余配色。
- **Markdown 渲染**：回复按 Markdown 渲染为 HTML（含代码块、行内代码、加粗等），对注入的 HTML 标签做了转义处理。

内置模型预设（模型名 → 供应商）：`deepseek-flash` / `deepseek-reasoner`（deepseek）、`qwen-plus`（openai 系）、`doubao-pro-32k`（doubao）。第三方具体 endpoint 由服务端配置解析。

---

### 数据库 Tab

通用数据库查看器，支持 **SQLite / MySQL / PostgreSQL / ODBC / Oracle**：

- SQLite 通过文件浏览直接连接（内置驱动）；
- 其余类型填写主机 / 端口 / 用户 / 密码 / 库名连接；
- 连接后可浏览表、执行 SQL、查看结果。

---

### 工具 Tab

「工具」是工具集散地，左侧分类导航 + 右侧工具视图，共分 6 大类：

**数据转换**
- 进制转换（内建）
- 时间戳换算（内建，秒 / 毫秒 / 微秒 ↔ 本地 / UTC）
- 单位换算 `ConvTab`：存储 / 带宽 / 温度 / 长度 / 时间
- 编码转换 `EncodingTab`：UUID / Hash / Base64 / URL / Hex 等
- URL / 编码批量处理（内建）

**编码 / 安全**
- 加密 / 编码演示（内建，MD5 / SHA1 / SHA256 / Base64）
- JWT 解码 `JwtTab`：解出 header / payload / sign
- 批量哈希 `HashTab`：拖入文件 → MD5 / SHA1 / SHA256 → 导出列表

**文本处理**
- 正则测试 `RegexpTab`：实时高亮 + 捕获分组
- 富文本编辑器 `RichTextTab`
- 日志 Tail `LogTailTab`：按块流式读取 GB 级日志、关键字过滤高亮、`tail -f` 跟随
- Markdown `MdToolTab`：编辑 + 实时预览
- 代码格式化 `FormatTab`：JSON / XML / 代码

**编辑 / 可视化**
- 十六进制编辑器 `HexEditorTab`：虚拟化视图，流畅浏览大文件
- 图片处理 `ImageTab`

**联网工具**
- 网页抓取（内建）：抓取页面、提取链接
- 在线小工具（内建）：天气、IP 归属、汇率换算等
- 导航地图 `MappingTab`：在线地图瓦片渲染 + 定位标示 + 网络拓扑图

**系统工具**
- 目录占用 `DirScanTab`：递归统计子目录大小，找出大文件
- 定时任务 `TimerTab`：到点响铃、执行命令、关机
- 屏幕取色 `ColorPickTab`：取鼠标像素色，复制 hex / RGB
- 剪贴板历史 `ClipboardTab`
- 文件比较 `DiffTab`：文本（行对齐）与二进制（十六进制）两种模式，并排 + 联动滚动（对标 Beyond Compare）
- 批量重命名 `BulkRenameTab`
- 串口助手 `SerialTab`
- 网口助手 `NetPortTab`

**其他**
- 设置 `SettingsTab`：按主界面大 tab 顺序（用户 / 系统 / 远程 / 文件 / 沟通 / 智能体 / 工具 / 娱乐）分组展示各自相关设置（见[配置存储](#配置存储)）

---

### 娱乐（股市 / 语言 / 游戏） Tab

#### 股市

股票行情模块**业务数据统一经 evwang 后端代理**，本地不再直连第三方行情接口（新浪接口地址只存在于服务端）：

- **实时行情**：请求 evwang `GET /api/v1/assistant/stock/quote`（携带 Bearer，服务端转发新浪返回 **GBK 原始字节**），客户端本地按 GBK 解码后自绘展示；
- **市场列表**：请求 evwang `GET /api/v1/assistant/stock/list`（服务端转发新浪 JSON），客户端解析不变；
- **K 线绘图本地完成**：自绘蜡烛 / 均线 / 成交量（无第三方依赖），可切换周期，属本地绘制操作，保留本地。

#### 语言

学习页分为「训练 / 测试 / 词库 / 排名」四块，词库课程统一由后端下发：
- 顶部词库下拉为各课程集合，选择后训练（闪卡）、测试（四选一）与词库表格均切换。
- 词库不再提供本地文本导入：点「**同步后端词库**」从 `GET /api/v1/language/sets` 拉取课程，按 `language+level+word` 合并到本地 SQLite（`exe` 同级 `language.db`），不覆盖已有掌握状态。
- 掌握状态与按掌握率的排名保存在本地。
- 客户端实现见 `tabs/languagetab.{h,cpp}`。

#### 游戏

「游戏」下含「英雄联盟」及多个占位游戏页，其中英雄联盟属典型**本地设备工具**，**未上移服务端、按既定架构保留本地**。原因：几乎全部能力都依赖访问用户本机（LCU 只监听 `127.0.0.1`，换肤宿主是本机外部进程），远程服务端技术上无法替代。

- **图鉴（英雄 / 装备）**：浏览内置**本地静态数据**表（`loadChampionData` / `loadItemData`），非网络资源。
- **客户端交互**：读取本机 `lockfile` 解析端口 / token，经 LCU HTTP API（127.0.0.1）直连读召唤师、排位、会话、好友、聊天等；本地连接 / 启动客户端 / TCLS 登录。
- **对局**：查看大厅、选人、接受对局、创建 / 开始 / 停止队列（LCU 本地操作）。
- **换肤**：编排本机外部宿主 `league-skin-core-host.exe`（状态 / 目录 / 应用 / 还原），本地进程调用。
- **云战绩（`refreshCloudHistory`）**：唯一涉及的**外部网络**请求，目标是 `lol.qq.com` 的 SGP 战绩接口。
  但所用鉴权来自本机 LCU 实时会话 token，**刻意**未将其转发到 evwang：
  - 若经服务端代理，需把有效登录态凭据透传给远程服务器，属凭据泄露反模式，与「密钥只存服务端」方向相悖；
  - SGP 地址固定可数，本地直连已可用，上云收益趋近于零。
  故该部分维持本地直连，**不迁移**。

---

## 登录与后端联调

在「用户」Tab 登录 edevwang 账号后，各业务页自动携带 Bearer 令牌调用后端。本仓库已
**移除本地 Python 后端**（`src/backend/`），接口统一对齐外部标准后端协议，详见
[backend-api.md](backend-api.md)（EVANG · Developer API）：统一响应 `{code, message, data}`、鉴权为
`Authorization: Bearer <access_token>`、基地址 `auth/server/baseUrl`（默认 `http://127.0.0.1:8080`，生产走 80 反代）。

- **认证 / 账号**：`common/authservice.{h,cpp}`（`AuthService`）
  - `POST /api/v1/sms/send` 发送短信验证码（打桩返回 `data.mock_code`）
  - `POST /api/v1/auth/login`  短信验证码登录（`{account,password,phone,sms_code}` → `data.access_token`）
  - `POST /api/v1/auth/refresh`、`POST /api/v1/auth/logout`、`GET /api/v1/auth/me`、`POST /api/v1/auth/password`
- **标准后端全量接口**：`common/restapi.{h,cpp}`（`RestApi`，覆盖 [backend-api.md](backend-api.md) 全部模块）
  - 账号 / 角色权限 / 项目 / 仓库代码 / 工单 / PR / 邮箱 / 站内消息 / Git / 系统监控与动态服务 / 健康检查
  - 统一经信号 `apiResult(key, data, error)` 回调，`key` 如 `"users:list"`、`"projects:mine"`。
- AI 对话：`POST /api/v1/assistant/ai/chat`（服务端代理第三方，SSE 流式）
- 股票行情：`GET /api/v1/assistant/stock/quote|list`（服务端转发新浪）
- 其他本地工具（系统信息、进制转换、抓包等）不依赖后端。

> 登录成功后 token 会同步写入 `AuthService`、`LiveService` 与 `RestApi`，
> 后续请求自动携带 `Authorization: Bearer <token>`。

---

## 全局快捷功能

- **F1**：全屏截图（Windows 全局热键，`RegisterHotKey`）；
- **F2**：将最近一次截图以浮动窗口钉在屏幕上（可再次按下切换钉住 / 取消，不受窗口切换遮挡）；
- 托盘图标：关窗后常驻系统托盘，可恢复显示 / 退出；
- 退出时进行系统资源清理（托盘、网络、截图窗口）；
- **注销 / 退出程序时自动清除本软件写入的 Git 全局配置（`user.name`/`user.email`）并删除生成的 SSH 密钥（`~/.ssh/id_ed25519`），确保软件不运行时不对系统留有 Git/SSH 残留干扰。**

---

## 项目结构

```
src/frontend/assistant/
├── main.cpp                      # 入口 + 全局崩溃日志处理器
├── mainwindow.{h,cpp}            # 主窗口、一级 Tab、托盘、全局热键、截图
├── screenshotwidget.{h,cpp}      # 截图与浮动钉住窗口
├── sshaskpass_main.cpp        # SSH_ASKPASS 辅助程序源码（Windows 密码免交互回填，无 Qt 依赖）
├── common/
│   ├── appsettings.{h,cpp}       # 全局配置单例（QSettings/注册表），定时器/AI/远程/沟通/娱乐 配置
│   ├── sshaskpass.h            # SSH_ASKPASS 环境变量注入 / 临时密码文件工具
│   ├── appnetwork.h              # 全局 QNetworkAccessManager 单例（自动走系统代理/TLS）
│   └── mdrender.{h,cpp}          # Markdown → HTML 轻量渲染
├── platform/
│   ├── platforminfo.h            # 统一接口 + 数据结构定义
│   ├── platforminfo_win.cpp      # Windows 实现（WMI / Win32 API）
│   ├── platforminfo_mac.cpp      # macOS 实现
│   └── platforminfo_linux.cpp    # Linux 实现
└── tabs/                         # 各功能页
    ├── systemtab.{h,cpp}         # 系统报告
    ├── sysreporttab.{h,cpp}      # 系统信息汇总 / 导出
    ├── networktab.{h,cpp}        # 网络容器页
    ├── httpclienttab.{h,cpp}     # HTTP 客户端（轻量 Postman）
    ├── diagtab.{h,cpp}           # 网络诊断聚合
    ├── packettab.{h,cpp}         # 抓包 / 流量
    ├── processtab.{h,cpp}        # 进程 / CPU TOP10 / 导出
    ├── monitortab.{h,cpp}        # 自绘 CPU/内存 曲线
    ├── piechart.{h,cpp}          # 饼图控件
    ├── remotectrltab.{h,cpp}     # 远程控制（ssh，Xshell 风格内联终端，支持嵌入模式）
    ├── remotetransfertab.{h,cpp} # 远程传输（scp/sftp，双栏，支持嵌入模式）
    ├── softanalyzetab.{h,cpp}    # 软件静态分析（拖放双页：PE 控制流图 / 资源文件架构）
    ├── debuggertab.{h,cpp}       # 动态调试（Windows Debug API）
    ├── pegraph.{h,cpp}           # 反汇编控制流图
    ├── stocktab.{h,cpp}          # 股市行情
    ├── klinechart.{h,cpp}        # 自绘 K 线图
    ├── aitab.{h,cpp}             # AI 聊天（OpenAI 兼容 + SSE）
    ├── servicetab.{h,cpp}        # 服务 / 计划任务管理
    ├── databasetab.{h,cpp}       # 通用数据库查看器
    ├── toolstab.{h,cpp}          # 工具集散地（分类导航 + 内建工具）
    ├── settingstab.{h,cpp}       # 设置页（按主界面大 tab 顺序分组）
    ├── convtab.{h,cpp}           # 单位换算
    ├── encodingtab.{h,cpp}       # 编码转换
    ├── jwttab.{h,cpp}            # JWT 解码
    ├── hashtab.{h,cpp}           # 批量文件哈希
    ├── regexptab.{h,cpp}         # 正则测试
    ├── richtexttab.{h,cpp}       # 富文本编辑器
    ├── logtailtab.{h,cpp}        # 大日志 Tail 查看器
    ├── mdtooltab.{h,cpp}         # Markdown 编辑器 + 预览
    ├── formattab.{h,cpp}         # 代码/JSON/XML 格式化
    ├── hexeditortab.{h,cpp}      # 十六进制编辑器
    ├── imagetab.{h,cpp}          # 图片处理
    ├── mappingtab.{h,cpp}        # 在线地图 + 拓扑图
    ├── dirscantab.{h,cpp}        # 目录占用分析
    ├── timertab.{h,cpp}          # 定时任务 / 倒计时
    ├── colorpicktab.{h,cpp}      # 屏幕取色器
    ├── clipboardtab.{h,cpp}      # 剪贴板历史
    ├── difftab.{h,cpp}           # 文件比较（文本/二进制）
    ├── bulkrenametab.{h,cpp}     # 批量重命名
    ├── serialtab.{h,cpp}         # 串口助手
    ├── netporttab.{h,cpp}        # 网口助手
    └── leaguetab.{h,cpp}         # 英雄联盟（LCU 直连 + 图鉴 + 云战绩）
```

---

## 常见问题

| 现象 | 说明与处理 |
| --- | --- |
| 远控 / 远传无法连接 | 确认目标主机已安装并启用 SSH 服务；Windows 需先启用「OpenSSH 服务器」功能。 |
| 密码登录失败 | Windows 下由内置 `sshaskpass.exe` 自动回填密码；Linux 若无 `sshpass` 需 `sudo apt install sshpass`，或改用密钥认证。 |
| 上传 / 下载无反应 | 确认远端路径可写、当前已连接成功，且本地 / 远程有选中文件。 |
| AI 回复 402 / 余额不足 | 对应云厂商账户未充值或余额不足，请到该服务商控制台充值后再试。 |
| AI 回复「连接断开」 | 检查网络 / 代理是否可访问所选模型接口；确认「设置 → AI 接口」已填写 API Key。 |
| 动态调试 / 抓包不可用 | 这两项仅 Windows 平台支持。 |
| 数据库连接失败 | 确认系统装有对应 Qt SQL 驱动（MySQL/PostgreSQL/ODBC/Oracle），并已安装相应客户端库。 |
| 程序退出异常 / 挂起 | 托盘或网络资源未正常释放；可查看 `assistant_crash.log` 定位。 |
| 点击标签闪退 | 请完整重建（清除 build 目录后重新构建），确保使用最新代码。 |