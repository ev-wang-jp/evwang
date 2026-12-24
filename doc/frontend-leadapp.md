# 获客查询 Agent（leadapp）

Python FastAPI Web 应用，多平台获客线索抓取：B站官方 API + 抖音/快手/小红书 Playwright 浏览器自动化。

## 技术栈

- **Web 框架**: FastAPI 0.115 + Uvicorn
- **模板**: Jinja2（服务端渲染，无前端构建）
- **HTTP 客户端**: aiohttp（B站官方 API 调用）
- **浏览器自动化**: Playwright（抖音/快手/小红书 SPA 渲染 + 扫码登录）
- **数据存储**: 内存字典（任务状态），cookie 存本地 `cookies/` 文件

## 目录结构

```
src/frontend/leadapp/
├── app.py              FastAPI 主入口（路由 + 会话 + 后端鉴权/用量占位）
├── crawler.py          爬虫核心（B站 WBI 签名 + Playwright 浏览器 + 扫码登录）
├── requirements.txt    Python 依赖
├── templates/          Jinja2 模板（login/index/progress/result）
├── static/style.css     前端样式
└── cookies/            各平台登录 cookie（首次扫码后自动生成）
```

> 旧的 Electron 打包产物（`dist_electron/`）已废弃，源码侧为纯 FastAPI 工程。

## 功能流程

1. **登录页**：手机号 + 验证码。当前为 mock 占位，后端鉴权服务就绪后由 `LEADAPP_BACKEND` 环境变量接入真实校验
2. **平台状态**：主页顶部展示各平台登录状态，未登录/token 失效的平台用黄色高亮提示，并提供「扫码登录」按钮
3. **扫码登录**：点击按钮弹出有头浏览器，用户手动扫码；检测到登录成功 cookie 后自动存 `cookies/{platform}.json`
4. **创建任务**：输入关键词、选择平台（逗号分隔）、自定义命中意向词（每行一个）、单帖评论上限
5. **用量校验**：每次点击"开始获取"先经后端用量子服务（首次免费、后续收费），不通过则拦截、不进入抓取
6. **进度页**：3 秒轮询 `/api/tasks/{id}/status`，进度条动画，完成后自动跳转结果页
7. **结果页**：展示所有命中意向词的评论，每条可点击原帖链接

## 后端对接（占位，待实现）

通过环境变量切换后端服务地址：

```bash
# 本地 mock 模式（默认，任意验证码/免费放行）
python app.py

# 对接后端
set LEADAPP_BACKEND=http://127.0.0.1:9000
python app.py
```

| 占位函数 | 位置 | 计划对接接口 | 职责 |
|---|---|---|---|
| `backend_login()` | `app.py` | `POST {BACKEND_URL}/auth/login` | 手机号+验证码鉴权，返回 token |
| `backend_consume()` | `app.py` | `POST {BACKEND_URL}/quota/consume` | 每次抓取前扣减用量，首次免费、后续收费 |

## 爬虫实现

### B站（bilibili）
- 直接调用官方 API，无需浏览器、无需扫码（匿名 WBI 签名）
- WBI 签名：从 `nav` 接口获取 img_url + sub_url，按 MIXIN_KEY_ENC_TAB 重排生成 mixin_key，缓存 1 小时
- 搜索接口：`/x/web-interface/search/type`（按 bvid 取前 5 个视频）
- 评论接口：`/x/v2/reply/wbi/main`（按热度排序，取前 N 条）

### 抖音/快手/小红书
- 抓取：Playwright Chromium **headless** 渲染
- 登录：Playwright Chromium **headful** 扫码，按标志 cookie（抖音 `sessionid` / 快手 `userId` / 小红书 `web_session`）判定成功
- 全局浏览器单例，每个平台用独立 context + 本地 cookie
- 搜索页等 `networkidle` 后滚动加载，逐个视频进详情页抓评论
- 选择器按 class 模糊匹配（`[class*="comment"]`），适配页面结构变化

## 本地运行

```bash
cd src/frontend/leadapp
pip install -r requirements.txt
playwright install chromium   # 首次需安装浏览器内核
python app.py
# 浏览器打开 http://127.0.0.1:8000
```

## 已知限制

- Python 3.14 暂不支持 Playwright（greenlet 无预编译包），需 Python 3.12/3.13
- 抖音/快手/小红书首次需手动扫码登录，cookie 自动存 `cookies/` 目录；cookie 失效后需重新扫码
- 登录成功标志 cookie 名为公开常识推断，若实际平台 cookie 名有变，调整 `crawler.py` 中 `LOGIN_COOKIE_MARK`
- 任务状态存内存，重启服务后丢失