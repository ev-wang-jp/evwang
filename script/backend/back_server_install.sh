#!/usr/bin/env bash
# EVANG 主服务安装脚本
# 用法：sudo bash script/backend/back_server_install.sh [--data-root DIR] [--reset-db]
#   运行即：停旧服务 → 删旧二进制与前端 → 装新主服务二进制 + systemd 单元 + 前端
#   默认：数据目录（db/main db/stock db/lang db/meal res/files res/videos res/softwares res/showcases services logs）与 config.conf 保留不动。
#   --reset-db  安装前清空 db/ 目录（数据库彻底重建），用于全新部署或引导重置。
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
ROOT="${EVWANG_DATA_ROOT:-/home/user/data}"
EVWANG_USER="evwang"
RESET_DB=0

BIN_SRC="$PROJECT_ROOT/output/backend/main_server"
CHESS_BIN="$PROJECT_ROOT/output/backend/chess_server"
VIDEO_BIN="$PROJECT_ROOT/output/backend/video_server"
WEB_SRC="$PROJECT_ROOT/output/frontend/web"
CONFIG_TEMPLATE="$SCRIPT_DIR/config.example.conf"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --data-root) ROOT="${2%/}"; shift 2 ;;
    --reset-db) RESET_DB=1; shift ;;
    -h|--help)
      echo "sudo bash script/backend/back_server_install.sh [--data-root DIR] [--reset-db]"
      exit 0 ;;
    *) echo "未知参数: $1"; exit 1 ;;
  esac
done

if [[ $EUID -ne 0 ]]; then
  echo "错误: 请用 root 或 sudo 运行"
  echo "   sudo bash script/backend/back_server_install.sh --data-root $ROOT"
  exit 1
fi

if [ ! -x "$BIN_SRC" ]; then
  echo "错误: 未找到 $BIN_SRC。请先运行 bash script/backend/back_server_build.sh"
  exit 1
fi

ROOT="${ROOT%/}"

echo "==> 目标根目录: $ROOT"

# ---- 1. 停掉旧服务 + 残留进程 ----
echo "==> 停止旧服务"
systemctl stop main_server 2>/dev/null || true
# 兜底：杀残留二进制，防止端口被占用
pkill -x main_server 2>/dev/null || true
# 旧版遗留单元（evwangd / evwang 等）一并清掉
for old in /etc/systemd/system/evwang*.service /etc/systemd/system/evwangd*.service \
           /lib/systemd/system/evwang*.service /lib/systemd/system/evwangd*.service; do
  [ -f "$old" ] || continue
  u="$(basename "$old")"
  case "$u" in main_server.service) continue ;; esac
  systemctl stop "$u" 2>/dev/null || true
  systemctl disable "$u" 2>/dev/null || true
  rm -f "$old"
done
pkill -x evwangd 2>/dev/null || true
pkill -x evwang-shell 2>/dev/null || true

# ---- 2. 删旧二进制 + 旧前端（数据不动；--reset-db 时连数据库一起清） ----
echo "==> 清理旧二进制 / 前端"
rm -f /etc/systemd/system/main_server.service
rm -rf "$ROOT/bin/main_server" "$ROOT/web"
rm -f /usr/local/bin/evwangd /usr/local/bin/evwang-shell
rm -rf /opt/evwang /etc/evwang

if [[ $RESET_DB -eq 1 ]]; then
  echo "==> --reset-db: 清空数据库目录 $ROOT/db/"
  rm -rf "$ROOT/db"
fi

systemctl daemon-reload

# ---- 3. 建用户 + 单根目录（已有则不重建） ----
echo "==> 创建运行账号与根目录"
id -u "$EVWANG_USER" >/dev/null 2>&1 || useradd -r -s /usr/sbin/nologin "$EVWANG_USER"
# 让账号能穿越父目录
d="$ROOT"
while [[ "$d" != "/" && "$d" != "." ]]; do
  chmod o+x "$d" 2>/dev/null || true
  d="$(dirname "$d")"
done

mkdir -p "$ROOT"/{bin,web,config,logs,services} \
         "$ROOT"/db/{main,stock,lang,meal} \
         "$ROOT"/res/{files,videos,softwares,showcases,meal/{ingredients,seasonings,dishes}}

# ---- 3.1 同步餐饮资源 ----
# 所有餐饮数据（图片 + 菜谱）统一放 <data_root>/db/meal/ 下，与数据库表同目录，
# 备份/迁移时打包一个 db/meal/ 就完整带走。
SRC_MEAL="$PROJECT_ROOT/res/meal"
if [ -d "$SRC_MEAL" ]; then
  echo "==> 同步餐饮资源 -> $ROOT/db/meal/"
  [ -d "$SRC_MEAL/ingredients" ] && cp -r "$SRC_MEAL/ingredients" "$ROOT/db/meal/"
  [ -d "$SRC_MEAL/seasonings" ] && cp -r "$SRC_MEAL/seasonings" "$ROOT/db/meal/"
  [ -d "$SRC_MEAL/dishes" ] && cp -r "$SRC_MEAL/dishes" "$ROOT/db/meal/"
  [ -f "$SRC_MEAL/cookbook.md" ] && cp "$SRC_MEAL/cookbook.md" "$ROOT/db/meal/"
else
  echo "  提示: 未找到 $SRC_MEAL，跳过餐饮资源同步"
fi

# ---- 3.2 同步视频资源 ----
# 测试视频随安装下发到 video_server 扫描目录，首次部署即可见列表。
# cp -n 不覆盖服务器上已有的视频（重新安装时保留运营上传的内容）。
SRC_VIDEOS="$PROJECT_ROOT/res/videos"
if [ -d "$SRC_VIDEOS" ] && ls "$SRC_VIDEOS"/*.mp4 >/dev/null 2>&1; then
  echo "==> 同步视频资源 -> $ROOT/res/videos/"
  mkdir -p "$ROOT/res/videos"
  cp -n "$SRC_VIDEOS"/*.mp4 "$ROOT/res/videos/"
else
  echo "  提示: 未找到 $SRC_VIDEOS/*.mp4，跳过视频资源同步"
fi

# ---- 4. 装主服务二进制 ----
echo "==> 安装主服务 -> $ROOT/bin/main_server"
install -m 0755 "$BIN_SRC" "$ROOT/bin/main_server"

# ---- 4.1 装五子棋服务 ----
if [ -x "$CHESS_BIN" ]; then
  echo "==> 安装五子棋服务 -> $ROOT/bin/chess_server"
  install -m 0755 "$CHESS_BIN" "$ROOT/bin/chess_server"
else
  echo "  提示: 未找到 $CHESS_BIN，跳过五子棋服务安装"
fi

# ---- 4.2 装视频服务 ----
if [ -x "$VIDEO_BIN" ]; then
  echo "==> 安装视频点播服务 -> $ROOT/bin/video_server"
  install -m 0755 "$VIDEO_BIN" "$ROOT/bin/video_server"
else
  echo "  提示: 未找到 $VIDEO_BIN，跳过视频服务安装"
fi

# ---- 5. config.conf ----
if [ ! -f "$ROOT/config/config.conf" ]; then
  echo "==> 生成配置 -> $ROOT/config/config.conf"
  JWT_SECRET="$(openssl rand -hex 32)"
  if [ -f "$CONFIG_TEMPLATE" ]; then
    sed -e "s|^data_root.*|data_root = $ROOT|" \
        -e "s|^jwt_secret.*|jwt_secret = $JWT_SECRET|" \
        -e "s|^http.bind.*|http.bind = 0.0.0.0|" \
        -e "s|^http.port.*|http.port = 80|" \
        -e "s|^http.static_root.*|http.static_root = $ROOT/web|" \
        "$CONFIG_TEMPLATE" | tr -d '\r' > "$ROOT/config/config.conf"
  else
    cat > "$ROOT/config/config.conf" <<EOF
data_root        = $ROOT
http.bind        = 0.0.0.0
http.port        = 80
http.stock_port  = 8000
http.language_port = 8001
http.meal_port  = 8002
http.lead_port  = 8003
http.llm_port    = 8004
http.chess_port  = 8005
http.video_port  = 8006
http.static_root = $ROOT/web
jwt_secret       = $JWT_SECRET
EOF
  fi
else
  echo "==> 复用已有 config.conf（保留原 jwt_secret）"
  # 主服务入口统一监听 0.0.0.0:80（与全新安装一致）。
  # 旧配置可能残留 http.bind=127.0.0.1 / http.port=8080 或缺省，导致外部访问 80 端口被拒。
  if grep -q '^http.bind' "$ROOT/config/config.conf"; then
    sed -i 's|^http\.bind.*|http.bind = 0.0.0.0|' "$ROOT/config/config.conf"
  else
    echo 'http.bind = 0.0.0.0' >> "$ROOT/config/config.conf"
  fi
  if grep -q '^http.port' "$ROOT/config/config.conf"; then
    sed -i 's|^http\.port.*|http.port = 80|' "$ROOT/config/config.conf"
  else
    echo 'http.port = 80' >> "$ROOT/config/config.conf"
  fi
  # 确保子服务端口项存在
  grep -q '^http.stock_port' "$ROOT/config/config.conf" || \
    echo 'http.stock_port = 8000' >> "$ROOT/config/config.conf"
  grep -q '^http.language_port' "$ROOT/config/config.conf" || \
    echo 'http.language_port = 8001' >> "$ROOT/config/config.conf"
  grep -q '^http.meal_port' "$ROOT/config/config.conf" || \
    echo 'http.meal_port = 8002' >> "$ROOT/config/config.conf"
  grep -q '^http.lead_port' "$ROOT/config/config.conf" || \
    echo 'http.lead_port = 8003' >> "$ROOT/config/config.conf"
  grep -q '^http.llm_port' "$ROOT/config/config.conf" || \
    echo 'http.llm_port = 8004' >> "$ROOT/config/config.conf"
  grep -q '^http.chess_port' "$ROOT/config/config.conf" || \
    echo 'http.chess_port = 8005' >> "$ROOT/config/config.conf"
  grep -q '^http.video_port' "$ROOT/config/config.conf" || \
    echo 'http.video_port = 8006' >> "$ROOT/config/config.conf"
fi

# ---- 6. systemd 单元 ----
echo "==> 安装 main_server.service"
cat > /etc/systemd/system/main_server.service <<EOF
[Unit]
Description=EVANG main server (single-root at $ROOT)
After=network.target

[Service]
User=$EVWANG_USER
ExecStart=$ROOT/bin/main_server -c $ROOT/config/config.conf
Restart=always
RestartSec=3
# 绑定低端口 + 操作系统防火墙（iptables/nft），供「网络网关」页放行/关闭子服务端口
AmbientCapabilities=CAP_NET_BIND_SERVICE CAP_NET_ADMIN
NoNewPrivileges=true

[Install]
WantedBy=multi-user.target
EOF

# ---- 6.1 systemd 单元：chess_server ----
if [ -x "$ROOT/bin/chess_server" ]; then
  echo "==> 安装 chess_server.service"
  cat > /etc/systemd/system/chess_server.service <<EOF
[Unit]
Description=EVANG chess server (Gomoku vs AI)
After=network.target main_server.service

[Service]
User=$EVWANG_USER
ExecStart=$ROOT/bin/chess_server --data-root $ROOT --jwt-secret $(grep '^jwt_secret' $ROOT/config/config.conf | cut -d= -f2 | xargs)
Restart=always
RestartSec=3

[Install]
WantedBy=multi-user.target
EOF
fi

# ---- 6.2 systemd 单元：video_server ----
if [ -x "$ROOT/bin/video_server" ]; then
  echo "==> 安装 video_server.service"
  cat > /etc/systemd/system/video_server.service <<EOF
[Unit]
Description=EVANG video streaming server
After=network.target main_server.service

[Service]
User=$EVWANG_USER
ExecStart=$ROOT/bin/video_server --data-root $ROOT --jwt-secret $(grep '^jwt_secret' $ROOT/config/config.conf | cut -d= -f2 | xargs) --videos-dir $ROOT/res/videos
Restart=always
RestartSec=3

[Install]
WantedBy=multi-user.target
EOF
fi

# ---- 7. 前端静态页 ----
echo "==> 部署前端 -> $ROOT/web/"
if [ -f "$WEB_SRC/index.html" ]; then
  cp -r "$WEB_SRC/." "$ROOT/web/"
else
  echo "  警告: $WEB_SRC/index.html 不存在（请先运行 front_web_build.sh），跳过前端部署"
fi

# ---- 8. 权限 + 启动 ----
chown -R "$EVWANG_USER":"$EVWANG_USER" "$ROOT"
chmod 750 "$ROOT"

systemctl daemon-reload
systemctl enable main_server 2>/dev/null || true
systemctl start main_server

# 启动子服务（如果存在）
systemctl enable chess_server 2>/dev/null && systemctl start chess_server 2>/dev/null || true
systemctl enable video_server 2>/dev/null && systemctl start video_server 2>/dev/null || true

if systemctl is-active --quiet main_server; then
  echo
  echo "===> 安装完成"
  echo "根目录: $ROOT  (bin / web / config / db / res / services / logs …)"
  echo "主服务 systemd: main_server.service"
  echo "访问: http://服务器IP"
else
  echo
  echo "!! main_server 启动失败，请查看: sudo systemctl status main_server"
  exit 1
fi