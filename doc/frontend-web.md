# Web 前端（使用方法）

> **⚠️ 当前状态：`src/frontend/web/` 目录在本检出中不存在。**
> 本文件为历史设计文档，描述 Vue3 + Vite + Element Plus 技术栈的 Web 管理端。
> 构建脚本 `script/frontend/front_web_build.sh` 仍在，但运行会因源码缺失而失败。
> 如需恢复，请从历史分支取回 `src/frontend/web/` 源码。

`src/frontend/web` 是后端的配套 Web 管理端：Vue3 + Vite + Element Plus +
Pinia + vue-i18n + vue-router。页面与后端模块一一对应，构建产物由后端静态托管。

## 开发 / 构建

```bash
cd src/frontend/web
npm install
npm run dev       # 开发调试（vite 热更新）
npm run build     # 生产构建 → output/frontend/web/（由 script/frontend/front_web_build.sh 封装）
npm run preview   # 本地预览构建产物
```

## 运行环境与配置

- 后端接口基址：`src/api/http.js` 中统一配置，默认同源（`/api/v1`）。
- 语言：zh / en / ja 三语（`src/i18n/`），右上角语言切换。
- 登录：`/login`，使用后端账号（超管 `admin` 初始密码见 config.example.conf）。

## 页面功能一览

**公开页**
- `/` 首页（Home）：对外门户 / 展示
- `/login`：登录
- `/third-party`：第三方服务入口
- `/meal`：吃了么（菜品 / 做法步骤 / 点击热度）
- `/self-apps`：自营项目列表（名称 + 介绍 + 下载入口）
- `/apps/:slug`：自营项目详情（介绍 + 下载）

**内部页（需登录，外部账号被拦截）**

| 路由 | 页面 | 说明 |
|------|------|------|
| `/projects` | 项目管理 | 1~3 级仅查看；4 级+ 新增 / 编辑 / 删除 / 成员管理 |
| `/mail` | 内部邮箱 | 收件 / 发信 |
| `/messages` | 消息管理 | 对外留言板处理 |
| `/settings` | 账号设置 | 个人 / 系统配置 |
| `/users` | 人员管理 | 账号管理（多级职级 / 积分） |
| `/departments` | 部门管理 | 部门与成员管理 |
| `/sysmonitor` | 系统监控 | CPU / 内存 / 磁盘（5/6 级） |
| `/services` | 服务一览 | 子服务上传 / 审批 / 启停 |
| `/network` | 网络网关 | 反向代理站点管理 |
| `/sitecontent` | 主页内容 | 门面展示 / 第三方服务维护 |
| `/files` | 文件管理 | 文件上传下载 / 目录操作 |

> 本目录与 `src/api/index.js`、`handler/` 路由一一对应；新增页面时同步注册
> `src/router/index.js` 并在 `MainLayout.vue` 加入导航即可。