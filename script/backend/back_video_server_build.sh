#!/usr/bin/env bash
# 单独编译独立视频点播服务 video_server（src/backend/video_server）。
# 最终产物: output/backend/video_server
# 依赖: cmake / g++(C++20) / libssl-dev
# 用法: bash script/backend/back_video_server_build.sh [Debug|Release]
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
VIDEO_DIR="$PROJECT_ROOT/src/backend/video_server"
VIDEO_BUILD="$VIDEO_DIR/build"
BIN="$VIDEO_BUILD/video_server"
OUT_DIR="$PROJECT_ROOT/output/backend"

BUILD_TYPE="${1:-Release}"
case "$BUILD_TYPE" in
  Debug|Release|MinSizeRel|RelWithDebInfo) ;;
  *) echo "错误: 非法构建类型 $BUILD_TYPE（可选 Debug/Release/MinSizeRel/RelWithDebInfo）" >&2; exit 1 ;;
esac

if [ ! -f "$VIDEO_DIR/CMakeLists.txt" ]; then
  echo "错误: 未找到 $VIDEO_DIR/CMakeLists.txt" >&2
  exit 1
fi

echo "==> 编译 video_server（$BUILD_TYPE）"
rm -rf "$VIDEO_BUILD"
cmake -S "$VIDEO_DIR" -B "$VIDEO_BUILD" -DCMAKE_BUILD_TYPE="$BUILD_TYPE"
cmake --build "$VIDEO_BUILD" --target video_server -j"$(nproc)"

if [ ! -f "$BIN" ]; then
  echo "错误: 产物缺失 $BIN" >&2
  exit 1
fi

echo "==> 发布产物 -> output/backend/"
mkdir -p "$OUT_DIR"
cp "$BIN" "$OUT_DIR/video_server"

echo "==> 清理中间产物（$VIDEO_BUILD）"
rm -rf "$VIDEO_BUILD"

echo "完成: $OUT_DIR/video_server"