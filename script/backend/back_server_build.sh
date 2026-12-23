#!/usr/bin/env bash
# 编译主服务 main_server（统一鉴权入口 + 业务 Handler）。
# 子服务 stock_server / language_server / meal_server 各自独立编译：
#   bash script/backend/back_stock_server_build.sh
#   bash script/backend/back_language_server_build.sh
#   bash script/backend/back_meal_server_build.sh
# 子服务不在安装脚本内部署，需登录 Web 后通过「服务管理」页上传启动。
# 最终产物: output/backend/main_server
# 依赖: cmake / g++(C++20) / libssl-dev
# 用法: bash script/backend/back_server_build.sh
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
OUT_DIR="$PROJECT_ROOT/output/backend"

SERVER_DIR="$PROJECT_ROOT/src/backend/server"
SERVER_BUILD="$SERVER_DIR/build"
BIN="$SERVER_BUILD/main_server"

echo "==> 编译主服务 main_server"
cmake -S "$SERVER_DIR" -B "$SERVER_BUILD" -DCMAKE_BUILD_TYPE=Release
cmake --build "$SERVER_BUILD" --target main_server -j"$(nproc)"

if [ ! -f "$BIN" ]; then
  echo "错误: 产物缺失 $BIN" >&2
  exit 1
fi

echo "==> 发布产物 -> output/backend/"
mkdir -p "$OUT_DIR"
cp "$BIN" "$OUT_DIR/main_server"

echo "==> 清理中间产物（$SERVER_BUILD）"
rm -rf "$SERVER_BUILD"

echo "完成: $OUT_DIR/main_server"
echo "子服务请分别运行 back_stock_server_build.sh / back_language_server_build.sh / back_meal_server_build.sh，再经 Web「服务管理」页上传启动。"