# 视频点播服务（video_server）

独立子服务，运行在 `:8006`，负责扫描视频目录、提供视频流（支持 HTTP Range）。
主服务 `:80` 反向代理，同时负责扣费逻辑（扣用户点数 + 写 points_log）。

## 防下载保护机制

为防止视频被随意下载，播放链路经过以下保护：

1. **一次性播放凭证**：主服务扣费后签发 JWT token（5 分钟过期），`type=video_stream`，`account=filename`
2. **URL 不暴露真实文件名**：stream_url 是 `/api/v1/videos/stream?token=xxx`，开发者工具看不到真实文件名
3. **强制 Range**：video_server 检查请求必须带 `Range: bytes=` 头，否则返回 403「禁止整文件下载」
   - 浏览器 `<video>` 标签播放时会自动发 Range 请求 → 正常播放
   - curl/wget/直接保存 → 没有 Range 头 → 被拒绝
4. **token 过期**：5 分钟后失效，即使 URL 泄露也无法长期使用

## 架构

```
前端 Videos.vue
  ↓
主服务 POST /api/v1/videos/play  →  扣费 + 签发 JWT token
       ↓
返回 stream_url = /api/v1/videos/stream?token=xxx
       ↓
前端 <video :src="stream_url">
       ↓
主服务 GET /api/v1/videos/stream?token=xxx  →  转发到 video_server :8006
       ↓
video_server 验证 JWT + 强制 Range  →  返回视频片段（206）
```

## 视频目录

视频文件放在 `<data_root>/res/videos/` 下（主服务首次启动自动创建该目录）：
```
/home/user/data/res/videos/
  ├── 0.mp4
  ├── 教程.mp4
  └── 会议录像.mp4
```

只扫描 `.mp4` / `.MP4` 扩展名的文件。

**安装时同步**：`back_server_install.sh` 会把开发机 `res/videos/*.mp4`（测试视频）
用 `cp -n` 下发到 `<data_root>/res/videos/`，首次部署即可见列表；重新安装不覆盖
服务器上已有的视频（`-n` = no clobber，保留运营上传的内容）。
systemd 单元启动 video_server 时显式传 `--videos-dir <data_root>/res/videos`，
与主服务创建的目录一致。

## 扣费规则

- 默认 **10 点/次**（硬编码，可在 `video_handler.cpp` 的 `cost` 变量调整）
- 扣费后写 `points_log`，reason 为 `观看视频:文件名`
- 点数不足返回 402 + 中文提示

## API

| 方法 | 路径 | 说明 |
|------|------|------|
| GET  | `/api/v1/videos` | 扫描目录返回视频列表 |
| POST | `/api/v1/videos/play` | 扣费 + 返回流地址 |
| GET  | `/api/v1/videos/stream?filename=xxx.mp4` | 视频流（支持 Range） |

## 编译 & 启动

```bash
# 编译
bash script/backend/back_video_server_build.sh

# 生产：经 Web「服务管理」页上传二进制 → 落盘 services/<uid>_video.bin
#       → 点「启动」，主服务以 daemon（setsid/nohup）方式拉起，脱离终端常驻
#       不走 systemd（仅 main_server 由 systemd 托管）
# 手动启动（仅本地调试用）：
./output/backend/video_server --port 8006 \
    --jwt-secret <your_secret> \
    --videos-dir /home/user/data/res/videos
```

## 配置

`config.conf` 中：
```ini
http.video_port = 8006
# http.video_target = http://127.0.0.1:8006
```

## 前端入口

侧边栏 → 视频点播 → `/videos`

- 网格展示视频卡片
- 点击弹窗确认扣费
- 弹窗内 video 播放器，支持进度拖拽