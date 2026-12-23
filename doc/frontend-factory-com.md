# 工厂通讯（factory-com）

`src/frontend/factory-com` 是**纯局域网**双向通讯系统：管理员（PC 上位机，H5）
与 N 台安卓客户端（App）。合并前分散于 `src/frontend/admin` /
`src/frontend/client` 两个独立工程，现为**单工程条件编译双端**：

```
┌─────────────────────────┐         ┌─────────────────────────┐
│  管理员端（H5 上位机）    │         │    安卓客户端（App）      │
│  src/pages/admin/**     │         │    src/pages/client/**  │
└───────────┬─────────────┘         └───────────┬─────────────┘
            │  HTTP/WS                         │  HTTP 探测 + WS
            │  多客户端连接  ← ← UDP 广播 → →   │  N 台设备
┌───────────┴──────────────────────────────────┴─────────────┐
│        上位机宿主  host/server.js（Node，位于工程内）      │
│        职责：TCP/WS 中转、上下线管理、消息转发、             │
│              历史消息回放、存储卡上报与默认卡下发、           │
│              UDP 局域网发现广播 + /api/probe 探测应答        │
└────────────────────────────────────────────────────────────┘
```

- **不依赖任何鉴权系统**：纯局域网点对点，宿主任访问 IP 接受连接。
- **双向通讯**：管理员可向任一客户端发消息，客户端也可主动向管理员发消息。
- **存储卡权限**：仅管理员可下发"默认存储卡"，客户端收到文件类消息后写入
  指定外接存储卡，并回传保存状态（保存中 / 已保存+路径 / 失败）。
- **离线检测**：45 秒无心跳判定离线，前端自动断线重连（1.6 倍递增，上限 15 秒）。

## 局域网发现机制（IP 不固定）

PC 上位机在局域网内 IP 不固定，安卓客户端按以下两步自动发现并连接：

1. **上位机广播**（宿主侧）：启动后每 3 秒向 `255.255.255.255:8089`
   （可用环境变量 `DISCOVER_PORT` 覆盖）发送 UDP 广播，内容为
   `{ t: 'factorycom-discover', name: '工厂通讯上位机', port }`；
   同时向各本机 IPv4 地址单发一份，兼容不支持广播回环的网络。
2. **客户端搜索**（App 侧，`src/utils/discover.js`）：
   - `getLocalIp()` 通过系统信息 / WifiManager 取本机 IPv4，据此推导当前网段
     `x.y.z.1~254`；若已手动填过上位机地址则优先用其网段。
   - 以 32 并发分批对网段内各 IP 请求 `http://<ip>:<port>/api/probe`，
     宿主命中即返回 `{ t: 'factorycom', name, port }`。
   - 命中的 IP 展示为候选列表，点选后自动填入 `ws://<ip>:<port>` 并可直接连接。

> 说明：uni-app 纯 JS 客户端**无 UDP Socket API**，故"收到广播"环节用
> HTTP 探测等价实现；UDP 广播通道保留，兼容后续原生 UDP 插件或更快速发现。

## 客户端默认名（机器名）

客户端连接页的设备名称默认取**安卓设备名**（机器名），可手动改名并持久化：

- `src/utils/device.js` 优先读 `Settings.Global.DEVICE_NAME` /
  `Settings.System.DEVICE_NAME`（Android 系统设置中的设备名）；
- 读取失败退回 `Android.Build.MODEL + MANUFACTURER`（如 `Pixel 7（Google）`）；
- 改名后存入 `factory_com_name`，下次打开沿用；`join` 消息携带该名称，管理员端
  客户端列表展示的即用户可读的机器名。

## 开发 / 构建

```bash
cd src/frontend/factory-com
npm install

npm run start:host    # 启动上位机宿主（node host/server.js，位于工程内）
npm run dev:h5        # 管理端开发（H5 热更新）
npm run dev:app       # 客户端开发（App 模式）

npm run build:h5      # 管理端 → dist/build/h5
npm run build:app     # 客户端资源包 → dist/build/app
npm run build:all     # 两端依次构建

# 一键脚本（封装 install + 构建 + 发布到 output/，见下）
bash script/frontend/front_factory_build.sh
```

## 运行环境与配置

- 宿主端口默认 `8087`，可用环境变量 `PORT` 覆盖；管理端静态产物目录默认
  `../factory-com/dist/build/h5`，可用 `ADMIN_DIST` 覆盖；UDP 发现广播端口默认
  `8089`，可用 `DISCOVER_PORT` 覆盖。
- 启动成功后打印：管理员界面 `http://<PC局域网IP>:8087`，
  客户端连接 `ws://<PC局域网IP>:8087`，并提示广播端口与探测端点。
- H5 登录页从 `location.host` 自动取宿主地址，无需手输。
- 客户端可点"搜索上位机"自动发现（无需知道 PC IP），也可手动输入
  `ws://<PC局域网IP>:8087` 连接（成功后持久化）。

## 目录结构

```
src/frontend/factory-com/src/
├── pages/
│   ├── admin/      管理端（#ifdef H5 挂载）
│   │   ├── index/    连接页
│   │   ├── devices/  客户端列表（查看/下发默认存储卡）
│   │   └── chat/     与指定客户端会话
│   └── client/     客户端（#ifdef APP-PLUS 挂载）
│       ├── index/    连接页
│       ├── chat/     与管理员会话
│       └── settings/ 存储卷扫描 / 权限修复
└── utils/
    ├── ws.js       连接逻辑（条件编译：H5 管理端 / APP 客户端）
    ├── store.js    响应式状态（条件编译两套 store）
    ├── media.js    语音录制/播放、base64 与图片/文件处理
    ├── storage.js  安卓存储卷枚举与写入（仅客户端使用）
    ├── discover.js 局域网发现（取本机 IP 推导网段 + /api/probe 扫描）
    └── device.js   安卓设备名（机器名）读取，供默认名称使用
```

## 安卓存储卡说明

- 外接 TF 卡通过 `getExternalFilesDirs` 枚举到独立卷路径，`storage.js` 列出所有
  存储卷（首卷为内部存储，后续为外置卡）。
- 仅管理员端可指定默认卡；客户端收到指令后把目标卡 id 保存在本地。
- "存储卡设置"页可随时重新扫描存储卷，外置卡不可写时跳系统设置修权限。

## 消息协议要点

客户端连接先 `join`（携带角色与存储卡列表），宿主回发 `welcome` / `peers` /
`history`；`ping`/`pong` 心跳 15s 一发、45s 无响应判离线；`msg` 支持
text/voice/image/file，`ack` 回执保存状态，`defaultCard` 下发默认存储卡，
`cards` 上报新扫描存储卷。详见源码目录内 `README.md`。