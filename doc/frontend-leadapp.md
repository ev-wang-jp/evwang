# 获客查询 Agent（leadapp）

Python **tkinter 桌面 GUI** 应用，多平台获客线索抓取：B站官方 API + 抖音/快手/小红书 Playwright 浏览器自动化。
后端鉴权、用量扣减、AI 线索提取全部走主服务 `main_server` 透传，本地不持有任何密钥。

## 技术栈

- **GUI**: tkinter（标准库，无额外 GUI 框架）
- **HTTP 客户端**: aiohttp（异步调主服务 API）
- **浏览器自动化**: Playwright（抖音/快手/小红书 SPA 渲染 + 扫码登录）
- **任务状态**: 内存字典（重启丢失），cookie 存本地 `cookies/` 文件

> 旧的 Electron 打包产物 `dist_electron/` 为历史残留，已不参与构建；
> 当前源码为纯 Python tkinter 工程，无需 `npm build` / 前端模板。

## 目录结构

```
src/frontend/leadapp/
├── app.py              tkinter GUI 主入口（登录页 + 主界面 + 后端调用）
├── crawler.py          爬虫核心（B站 WBI 签名 + Playwright 浏览器 + 扫码登录）
├── cookies/            各平台登录 cookie（首次扫码后自动生成，不入库）
└── dist_electron/      旧 Electron 打包残留（已废弃，可忽略）
```

## 功能流程

1. **登录页**：手机号 + 短信验证码。验证码经主服务 `POST /api/v1/sms/send` 发送，
   沙箱模式下返回 `mock_code`；登录走 `POST /api/v1/auth/login`（手机号 + sms_code）。
2. **主界面**：左侧控制面板（关键词 / 命中意向词 / 平台勾选 / 单帖评论上限），
   右侧上方运行日志（滚动）、下方线索表格（用户 / 联系方式 / 内容）。
3. **用量校验**：点「开始抓取」先 `POST /api/v1/leadgen/quota/consume` 扣减用量，
   不通过则拦截、不进入抓取。
4. **抓取执行**：
   - B站：直接调官方 API（WBI 签名），无需浏览器；
   - 抖音/快手/小红书：Playwright Chromium headless 渲染，逐视频进详情页抓评论。
5. **AI 线索提取**：抓取完成后调 `POST /api/v1/llm/chat`（source=leadapp，走 llm_server 网关，
   密钥只存服务端），由 DeepSeek 从命中评论中提取结构化线索（user/contact/content），
   填入右侧表格。

## 后端对接（已实现）

后端地址经环境变量切换：

```bash
# 生产（默认）
set LEADAPP_BACKEND=http://evwang.top
python app.py

# 本地开发
set LEADAPP_BACKEND=http://127.0.0.1:8080
python app.py
```

| 函数 | 位置 | 对接接口 | 职责 |
|---|---|---|---|
| `backend_send_sms()` | `app.py` | `POST {BACKEND_URL}/api/v1/sms/send` | 发送短信验证码，沙箱返回 mock_code |
| `backend_login()` | `app.py` | `POST {BACKEND_URL}/api/v1/auth/login` | 手机号 + 短信验证码登录，返回 access_token |
| `backend_consume()` | `app.py` | `POST {BACKEND_URL}/api/v1/leadgen/quota/consume` | 每次抓取前扣减用量 |
| `analyze_leads_with_deepseek()` | `app.py` | `POST {BACKEND_URL}/api/v1/llm/chat` | DeepSeek 从评论提取结构化线索表格 |

> `source=leadapp` 标识传给 llm_server，已在 lead_server 付过抓取额度的用户此处免费。

## 爬虫实现

### B站（bilibili）
- 直接调用官方 API，无需浏览器、无需扫码（匿名 WBI 签名）
- WBI 签名：从 `nav` 接口获取 img_url + sub_url，按 MIXIN_KEY_ENC_TAB 重排生成 mixin_key
- 搜索接口：`/x/web-interface/search/type`（按 bvid 取前 5 个视频）
- 评论接口：`/x/v2/reply/wbi/main`（按热度排序，取前 N 条）

### 抖音/快手/小红书
- 抓取：Playwright Chromium **headless** 渲染
- 登录：Playwright Chromium **headful** 扫码，按标志 cookie 判定成功
- 全局浏览器单例，每个平台用独立 context + 本地 cookie
- 选择器按 class 模糊匹配（`[class*="comment"]`），适配页面结构变化

### 意向分级
- 命中强意向词（多少钱 / 价格 / 怎么联系 / 怎么买 / 购买 / 报价 / 费用 / 链接 / 哪里买 / 怎么获取 / 如何购买）为 **hot**
- 其余命中意向词为 **warm**

## 本地运行

```bash
cd src/frontend/leadapp
pip install aiohttp playwright
playwright install chromium   # 首次需安装浏览器内核
python app.py
# 弹出 tkinter 窗口（880x680），无需浏览器
```

## 已知限制

- Python 3.14 暂不支持 Playwright（greenlet 无预编译包），需 Python 3.12/3.13
- 抖音/快手/小红书首次需手动扫码登录，cookie 自动存 `cookies/` 目录；cookie 失效后需重新扫码
- 任务状态存内存，重启应用后丢失
- GUI 为 tkinter 标准控件，无主题美化；深色/浅色跟随系统