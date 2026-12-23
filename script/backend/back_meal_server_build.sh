#!/usr/bin/env bash
# 单独编译独立餐品服务 meal_server（src/backend/meal_server）。
# 仅编译这一个服务，不触碰 main_server / stock_server / language_server，便于单独验证。
# 最终产物: output/backend/meal_server
# 依赖: cmake / g++(C++20) / libssl-dev
# 用法: bash script/backend/back_meal_server_build.sh [Debug|Release]
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
MEAL_DIR="$PROJECT_ROOT/src/backend/meal_server"
MEAL_BUILD="$MEAL_DIR/build"
BIN="$MEAL_BUILD/meal_server"
OUT_DIR="$PROJECT_ROOT/output/backend"

BUILD_TYPE="${1:-Release}"
case "$BUILD_TYPE" in
  Debug|Release|MinSizeRel|RelWithDebInfo) ;;
  *) echo "错误: 非法构建类型 $BUILD_TYPE（可选 Debug/Release/MinSizeRel/RelWithDebInfo）" >&2; exit 1 ;;
esac

if [ ! -f "$MEAL_DIR/CMakeLists.txt" ]; then
  echo "错误: 未找到 $MEAL_DIR/CMakeLists.txt" >&2
  exit 1
fi

echo "==> 编译 meal_server（$BUILD_TYPE）"
# 清理可能残留的其它平台（如 Windows MSVC）CMake 缓存，避免 WSL/Linux 下误读
rm -rf "$MEAL_BUILD"
cmake -S "$MEAL_DIR" -B "$MEAL_BUILD" -DCMAKE_BUILD_TYPE="$BUILD_TYPE"
cmake --build "$MEAL_BUILD" --target meal_server -j"$(nproc)"

if [ ! -f "$BIN" ]; then
  echo "错误: 产物缺失 $BIN" >&2
  exit 1
fi

echo "==> 发布产物 -> output/backend/"
mkdir -p "$OUT_DIR"
cp "$BIN" "$OUT_DIR/meal_server"

echo "==> 清理中间产物（$MEAL_BUILD）"
rm -rf "$MEAL_BUILD"

echo "完成: $OUT_DIR/meal_server"