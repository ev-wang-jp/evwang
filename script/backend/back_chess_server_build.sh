#!/usr/bin/env bash
# 单独编译独立五子棋服务 chess_server（src/backend/chess_server）。
# 最终产物: output/backend/chess_server
# 依赖: cmake / g++(C++20) / libssl-dev
# 用法: bash script/backend/back_chess_server_build.sh [Debug|Release]
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
CHESS_DIR="$PROJECT_ROOT/src/backend/chess_server"
CHESS_BUILD="$CHESS_DIR/build"
BIN="$CHESS_BUILD/chess_server"
OUT_DIR="$PROJECT_ROOT/output/backend"

BUILD_TYPE="${1:-Release}"
case "$BUILD_TYPE" in
  Debug|Release|MinSizeRel|RelWithDebInfo) ;;
  *) echo "错误: 非法构建类型 $BUILD_TYPE（可选 Debug/Release/MinSizeRel/RelWithDebInfo）" >&2; exit 1 ;;
esac

if [ ! -f "$CHESS_DIR/CMakeLists.txt" ]; then
  echo "错误: 未找到 $CHESS_DIR/CMakeLists.txt" >&2
  exit 1
fi

echo "==> 编译 chess_server（$BUILD_TYPE）"
rm -rf "$CHESS_BUILD"
cmake -S "$CHESS_DIR" -B "$CHESS_BUILD" -DCMAKE_BUILD_TYPE="$BUILD_TYPE"
cmake --build "$CHESS_BUILD" --target chess_server -j"$(nproc)"

if [ ! -f "$BIN" ]; then
  echo "错误: 产物缺失 $BIN" >&2
  exit 1
fi

echo "==> 发布产物 -> output/backend/"
mkdir -p "$OUT_DIR"
cp "$BIN" "$OUT_DIR/chess_server"

echo "==> 清理中间产物（$CHESS_BUILD）"
rm -rf "$CHESS_BUILD"

echo "完成: $OUT_DIR/chess_server"