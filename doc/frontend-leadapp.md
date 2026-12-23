# 获客查询 Agent（leadapp）

Python FastAPI Web 应用，多平台获客线索抓取：B站官方 API + 抖音/快手/小红书 Playwright 浏览器自动化。

## 技术栈

- **Web 框架**: FastAPI 0.115 + Uvicorn
- **模板**: Jinja2（服务端渲染，无前端构建）
- **HTTP 客户端**: aiohttp（B站官方 API 调用）
- **浏览器自动化**: Playwright（抖音/快手/小红书 SPA 渲染）
- **数据存储**: 内存字典（任务状态），cookie 存本地文件

## 目录结构

```
src/frontend/leadapp/
├── app.py              FastAPI 主入口（路由 + 会话管理）
├── crawler.py          爬虫核心（B站 WBI 签名 + Playwright 浏览器管理）
└── dist_electron/      Electron 打包产物（win-unpacked/）
    └── win-unpacked/   Windows 免安装版（app.asar 含前端构建产物）
```

> 注：早期版本的 `requirements.txt` / `templates/` / `static/` / `cookies/` 已合并入
> Electron 打包产物（`dist_electron/win-unpacked/resources/app.asar/`），源码侧仅保留
> `app.py` + `crawler.py` 两个 Python 文件。

## 功能流程

1. **登录页**：手机号 + 验证码（测试环境任意验证码即可），cookie 存会话
2. **创建任务**：输入关键词、选择平台（逗号分隔）、自定义命中意向词（每行一个）、单帖评论上限
3. **进度页**：自动 3 秒轮询 `/api/tasks/{id}/status`，进度条缓动动画，完成后自动跳转结果页
4. **结果页**：展示所有命中意向词的评论，每条可点击原帖链接

## 爬虫实现

### B站（bilibili）
- 直接调用官方 API，无需浏览器
- WBI 签名：从 `nav` 接口获取 img_url + sub_url，按 MIXIN_KEY_ENC_TAB 重排生成 mixin_key
- 搜索接口：`/x/web-interface/search/type`（按 bvid 取前 5 个视频）
- 评论接口：`/x/v2/reply/wbi/main`（按热度排序，取前 N 条）

### 抖音/快手/小红书
- Playwright Chromium headless 渲染
- 全局浏览器单例，每个平台用独立 context + 本地 cookie
- 搜索页等 `networkidle` 后滚动加载，逐个视频进详情页抓评论
- 选择器按 class 模糊匹配（`[class*="comment"]`），适配页面结构变化

## 本地运行

```bash
cd src/frontend/leadapp
pip install -r requirements.txt
python app.py
# 浏览器打开 http://127.0.0.1:8000
```

## 已知限制

- Python 3.14 暂不支持 Playwright（greenlet 无预编译包），需 Python 3.12/3.13
- 抖音/快手/小红书首次需手动扫码登录，cookie 自动存 `cookies/` 目录
- 任务状态存内存，重启服务后丢失