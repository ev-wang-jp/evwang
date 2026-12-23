#!/usr/bin/env bash
# 单独编译独立股票行情服务 stock_server（src/backend/stock_server）。
# 仅编译这一个服务，不触碰 main_server / language_server，便于单独验证。
# 最终产物: output/backend/stock_server
# 依赖: cmake / g++(C++20) / libssl-dev
# 用法: bash script/backend/back_stock_server_build.sh [Debug|Release]
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
STOCK_DIR="$PROJECT_ROOT/src/backend/stock_server"
STOCK_BUILD="$STOCK_DIR/build"
BIN="$STOCK_BUILD/stock_server"
OUT_DIR="$PROJECT_ROOT/output/backend"

BUILD_TYPE="${1:-Release}"
case "$BUILD_TYPE" in
  Debug|Release|MinSizeRel|RelWithDebInfo) ;;
  *) echo "错误: 非法构建类型 $BUILD_TYPE（可选 Debug/Release/MinSizeRel/RelWithDebInfo）" >&2; exit 1 ;;
esac

if [ ! -f "$STOCK_DIR/CMakeLists.txt" ]; then
  echo "错误: 未找到 $STOCK_DIR/CMakeLists.txt" >&2
  exit 1
fi

echo "==> 编译 stock_server（$BUILD_TYPE）"
# 清理可能残留的其它平台（如 Windows MSVC）CMake 缓存，避免 WSL/Linux 下误读
rm -rf "$STOCK_BUILD"
cmake -S "$STOCK_DIR" -B "$STOCK_BUILD" -DCMAKE_BUILD_TYPE="$BUILD_TYPE"
cmake --build "$STOCK_BUILD" --target stock_server -j"$(nproc)"

if [ ! -f "$BIN" ]; then
  echo "错误: 产物缺失 $BIN" >&2
  exit 1
fi

echo "==> 发布产物 -> output/backend/"
mkdir -p "$OUT_DIR"
cp "$BIN" "$OUT_DIR/stock_server"

echo "==> 清理中间产物（$STOCK_BUILD）"
rm -rf "$STOCK_BUILD"

echo "完成: $OUT_DIR/stock_server"