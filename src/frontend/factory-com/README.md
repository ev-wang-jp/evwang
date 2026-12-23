# 工厂通讯（factory-com）

管理员（PC 上位机）与 N 台安卓客户端之间的**纯局域网**双向通讯系统。
本工程为合并后的单工程宇-app 应用：同一份代码，通过条件编译分别产出 **管理端（H5）** 与 **客户端（安卓 App）** 两种产物。

## 一、系统架构

```
┌─────────────────────────┐         ┌─────────────────────────┐
│  管理员端（H5 上位机）    │         │    安卓客户端（App）      │
│  src/pages/admin/**     │         │    src/pages/client/**  │
│  uni-app 单工程          │         │    uni-app 单工程        │
└───────────┬─────────────┘         └───────────┬─────────────┘
            │  HTTP/WS                         │  HTTP 探测 + WS
            │  多客户端连接 v  ← UDP 广播 → →   │  N 台设备
┌───────────┴──────────────────────────────────┴─────────────┐
│        上位机宿主  host/server.js（Node）                  │
│        职责：WebSocket 中转、上下线管理、消息转发、           │
│              历史消息回放、存储卡上报与默认卡下发、           │
│              UDP 局域网发现广播 + /api/probe 探测应答        │
│        同时托管管理端 H5 静态页面（dist/build/h5）            │
└────────────────────────────────────────────────────────────┘
```

- **不依赖任何鉴权系统**：纯局域网点对点，宿主任访问 IP 接受连接。
- **双向通讯**：管理员可向任一客户端发消息，客户端也可主动向管理员发消息。
- **存储卡权限**：仅管理员可下发“默认存储卡”，客户端收到文件类消息后写入指定外接存储卡，并回传保存状态（保存中 / 已保存+路径 / 失败）。
- **离线检测**：45 秒无心跳判定离线，前端自动断线重连（1.6 倍递增，上限 15 秒）。
- **自动发现**：局域网内 PC IP 不固定，宿主每 3 秒发 UDP 广播；客户端点“搜索上位机”取本机 IP 推导网段，经 `/api/probe` 探测命中后自动填入地址。
- **默认机器名**：客户端默认名称取安卓系统设备名（读 `Settings.Global.DEVICE_NAME`），可手动改名并持久化。

## 二、目录说明

```
src/frontend/factory-com/
├── host/                   Node 上位机宿主（WebSocket 中转 + 静态页面托管）
│   └── server.js           零依赖，node 直接运行
├── package.json            编译 / 开发 / 启动宿主脚本
└── src/
    ├── pages/
    │   ├── admin/          管理员端页面（H5 编译，条件编译生效）
    │   │   ├── index/        连接页
    │   │   ├── devices/      客户端列表（查看/下发默认存储卡）
    │   │   └── chat/         与指定客户端会话
    │   └── client/         客户端页面（App 编译，条件编译生效）
    │       ├── index/        连接页
    │       ├── chat/         与管理员会话
    │       └── settings/     存储卷扫描 / 权限修复
    └── utils/
        ├── ws.js           连接逻辑（条件编译：H5 管理端 / APP 客户端）
        ├── store.js        响应式状态（条件编译两套 store）
        ├── media.js        语音录制/播放、base64 与图片/文件处理
        ├── storage.js      安卓存储卷枚举与写入（仅客户端使用）
        ├── discover.js     局域网发现（取本机 IP 推导网段 + /api/probe 扫描）
        └── device.js       安卓设备名（机器名）读取，供默认名称使用
```

路由由 [pages.json](file:///C:/Users/evwang_test/project/src/frontend/factory-com/src/pages.json) 按条件编译区分：
- `#ifdef H5` 只挂载 `pages/admin/**`
- `#ifdef APP-PLUS` 只挂载 `pages/client/**`

## 三、编译与运行

### 1. 安装依赖

```bash
cd src/frontend/factory-com
npm install
```

### 2. 启动上位机宿主（必须最先启动）

```bash
npm run start:host
# 等价于 node host/server.js
# 端口默认 8087，可通过环境变量 PORT 修改；管理端静态产物默认 host/../dist/build/h5，可通过 ADMIN_DIST 指定
```

启动成功后会打印：

```
工厂通讯上位机（管理端宿主）已启动
  管理员界面: http://localhost:8087  或  http://<PC局域网IP>:8087
  客户端连接: ws://<PC局域网IP>:8087
```

### 3. 编译管理端（H5）

```bash
npm run build:h5      # 产物 src/frontend/factory-com/dist/build/h5
```

编译完成后，浏览器打开 `http://<PC局域网IP>:8087` 即为管理端界面（由宿主直接托管，无需单独起 Web 服务）。

开发模式（可选，热更新需要单独起 dev server，管理端地址为插件自身 URL）：

```bash
npm run dev:h5
```

### 4. 编译客户端（安卓 App）

方式一 **CLI 编译资源包**（产出 App 资源，非 APK）：

```bash
npm run build:app     # 产物 src/frontend/factory-com/dist/build/app
```

把 `dist/build/app` 作为本地打包资源，导入 HBuilderX Studio 使用 **发行 → 原生 App-云打包** 生成 APK。

方式二 **HBuilderX 直接运行**：
用 HBuilderX 打开 `src/frontend/factory-com` 目录，运行到 Android 模拟器/真机，或“发行 → 原生 App-云打包”。

### 5. 一键构建

```bash
npm run build:all     # 依次执行 build:h5 与 build:app
# 或使用仓库统一脚本（安装依赖 + 双端构建 + 发布到 output/frontend/factory-com/）：
bash script/frontend/front_factory_build.sh
```

> 更多说明见仓库文档 [doc/frontend-factory-com.md](../../../doc/frontend-factory-com.md)。

## 四、日常使用流程

1. PC 执行 `npm run start:host` 启动宿主，确认防火墙放行 8087 端口（`netstat -ano | findstr 8087` 可查监听）。
2. PC 执行 `npm run build:h5`，浏览器打开 `http://<PC局域网IP>:8087`，进入管理端连接页，连接成功即显示在线客户端列表。
3. 安卓手机安装客户端 APK，连接页输入 `ws://<PC局域网IP>:8087` 并点“连接管理员”。
4. 管理端在客户端列表点击设备可进入会话；点击“设置默认卡”可从该设备上报的存储卷中指定默认存储卡。
5. 客户端收到图片/语音/文件时自动写入指定外接存储卡，并回传保存状态；管理员在会话气泡中可见“已存至：路径”。

## 五、存储卡说明（安卓客户端）

- 手机外接 TF 卡可通过 `getExternalFilesDirs` 枚举到独立卷路径，`storage.js` 会列出所有存储卷（首卷为内部存储，后续为外置卡）。
- 仅管理员端可指定默认卡；客户端收到指令后把目标卡 id 保存在本地，后续文件写入该卷。
- 客户端“存储卡设置”页可随时重新扫描存储卷，并在系统不允许写外置卡时跳转系统设置修复权限。
- 外置卡若显示“不可写”，需在系统设置中允许本应用“访问所有文件”，或确认 TF 卡未损坏/未加密。

## 六、消息协议（宿主导向，供扩展参考）

客户端连上后先 `join`（携带角色与存储卡列表），管理员 add `join` 后宿主回发 `welcome` / `peers` / `history`；
后续通过以下消息维持：

| 类型 | 方向 | 说明 |
| ---- | ---- | ---- |
| `ping` / `pong` | 双向 | 心跳，15s 一发，45s 无响应判离线 |
| `join` | 客户端→宿主 | 注册，携带 `role/cards` |
| `peers` | 宿主→各端 | 全量在线列表 |
| `peer` | 宿主广播 | 单设备上下线/存储卡变化通知 |
| `msg` | 双向 | `{id,kind,text,data,name,mime,card}`，kind 支持 text/voice/image/file |
| `ack` | 客户端→宿主→管理员 | 回执 `{state: read/saved/failed, card, path}` |
| `defaultCard` | 管理员→宿主→客户端 | 下发指定默认存储卡 `{cardId}` |
| `cards` | 客户端→宿主 | 上报新扫描的存储卷 |

## 七、开发注意

- 共享逻辑位于 `utils/`，其中 `ws.js` / `store.js` 使用 uni-app 条件编译注释区分两端行为，改动时注意 `#ifdef H5` 与 `#ifdef APP-PLUS` 边界。
- H5 端 `location.host` 即宿主地址，自动填入连接页，无需手输。
- `manifest.json` 已预置安卓所需权限（网络 / 录音 / 存储读写等）。