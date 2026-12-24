#!/usr/bin/env bash
# EVANG 主服务卸载脚本（back_server_install.sh 的反向操作）
# 用法：sudo bash script/backend/back_server_uninstall.sh [--data-root DIR] [--keep-data]
#   默认彻底清除：停服务 → 删 systemd 单元 → 删二进制/前端/数据目录 → 删运行账号
#   --keep-data  保留数据目录（db/res/config/logs），只删服务本体
set -euo pipefail

ROOT="${EVWANG_DATA_ROOT:-/home/user/data}"
EVWANG_USER="evwang"
KEEP_DATA=0

while [[ $# -gt 0 ]]; do
  case "$1" in
    --data-root) ROOT="${2%/}"; shift 2 ;;
    --keep-data) KEEP_DATA=1; shift ;;
    -h|--help)
      echo "sudo bash script/backend/back_server_uninstall.sh [--data-root DIR] [--keep-data]"
      exit 0 ;;
    *) echo "未知参数: $1"; exit 1 ;;
  esac
done

if [[ $EUID -ne 0 ]]; then
  echo "错误: 请用 root 或 sudo 运行"
  echo "   sudo bash script/backend/back_server_uninstall.sh --data-root $ROOT"
  exit 1
fi

ROOT="${ROOT%/}"

# 安全护栏：拒绝删除可疑目录，防止误操作（rm -rf 以 root 执行不可恢复）
case "$ROOT" in
  ""|"/"|"/root"|"/home"|"/home/user"|"/var"|"/etc"|"/usr")
    echo "错误: 数据根目录 '$ROOT' 太危险，已拒绝执行。"
    echo "      请用 --data-root 明确指定（默认 /home/user/data）"
    exit 1 ;;
esac

echo "========================================================"
echo " EVANG 卸载"
echo "   数据根目录: $ROOT"
echo "   保留数据:   $([ $KEEP_DATA -eq 1 ] && echo 是 || echo 否)"
echo "========================================================"

# ---- 1. 停止并删除 systemd 单元（主服务 + 旧版遗留单元） ----
echo "==> 停止并删除 systemd 单元"
# 主服务单元
systemctl stop main_server 2>/dev/null || true
systemctl disable main_server 2>/dev/null || true
rm -f /etc/systemd/system/main_server.service
# 旧版遗留单元（evwangd / evwang 等）一并清掉
for unit in /etc/systemd/system/evwang*.service /etc/systemd/system/evwangd*.service \
           /lib/systemd/system/evwang*.service /lib/systemd/system/evwangd*.service; do
  [ -f "$unit" ] || continue
  systemctl stop "$unit" 2>/dev/null || true
  systemctl disable "$unit" 2>/dev/null || true
  rm -f "$unit"
done
systemctl daemon-reload
systemctl reset-failed 2>/dev/null || true

# ---- 2. 兜底杀残留进程（防端口占用 / 文件句柄） ----
echo "==> 清理残留进程"
for proc in main_server evwangd evwang-shell meal_server stock_server language_server; do
  pkill -x "$proc" 2>/dev/null && echo "  killed: $proc" || true
done
sleep 1

# ---- 3. 删安装的二进制 / 客户端 ----
echo "==> 删除二进制与客户端"
rm -f "$ROOT/bin/main_server"
rm -f /usr/local/bin/evwangd /usr/local/bin/evwang-shell
rm -rf /opt/evwang /etc/evwang

# ---- 4. 删数据目录（默认彻底清除） ----
if [[ $KEEP_DATA -eq 1 ]]; then
  echo "==> 保留数据目录: $ROOT（仅删除 web/ 前端与 bin/ 二进制）"
  rm -rf "$ROOT/web"
else
  echo "==> 删除整个数据目录: $ROOT"
  rm -rf "$ROOT"
fi

# ---- 5. 删除运行账号 ----
if id -u "$EVWANG_USER" >/dev/null 2>&1; then
  echo "==> 删除运行账号: $EVWANG_USER"
  userdel "$EVWANG_USER" 2>/dev/null || true
fi

echo
echo "===> 卸载完成"
echo "提示: 「网络网关」页添加的 iptables 放行规则不在本脚本范围内，"
echo "      如需清理可执行: sudo iptables -L -n --line-numbers 检查后逐条删除"