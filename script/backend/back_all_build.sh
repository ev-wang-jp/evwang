#!/usr/bin/env bash
# 全量编译所有后端服务：main_server / stock_server / meal_server / language_server / lead_server / llm_server / chess_server / video_server
# 最终产物统一输出到 output/backend/
# 依赖: cmake / g++(C++20) / libssl-dev
# 用法: bash script/backend/back_all_build.sh [Debug|Release]
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
OUT_DIR="$PROJECT_ROOT/output/backend"
BACKEND_DIR="$PROJECT_ROOT/src/backend"

BUILD_TYPE="${1:-Release}"
case "$BUILD_TYPE" in
  Debug|Release|MinSizeRel|RelWithDebInfo) ;;
  *) echo "错误: 非法构建类型 $BUILD_TYPE（可选 Debug/Release/MinSizeRel/RelWithDebInfo）" >&2; exit 1 ;;
esac

mkdir -p "$OUT_DIR"

# 通用编译函数
# 参数: $1=服务目录名  $2=二进制名
build_one() {
  local svc_dir="$BACKEND_DIR/$1"
  local svc_build="$svc_dir/build"
  local bin="$svc_build/$2"

  if [ ! -f "$svc_dir/CMakeLists.txt" ]; then
    echo "错误: 未找到 $svc_dir/CMakeLists.txt" >&2
    exit 1
  fi

  echo ""
  echo "========================================"
  echo "==> 编译 $2（$BUILD_TYPE）"
  echo "========================================"
  rm -rf "$svc_build"
  cmake -S "$svc_dir" -B "$svc_build" -DCMAKE_BUILD_TYPE="$BUILD_TYPE"
  cmake --build "$svc_build" --target "$2" -j"$(nproc)"

  if [ ! -f "$bin" ]; then
    echo "错误: 产物缺失 $bin" >&2
    exit 1
  fi

  echo "==> 发布产物 $2 -> output/backend/"
  cp "$bin" "$OUT_DIR/$2"

  echo "==> 清理中间产物（$svc_build）"
  rm -rf "$svc_build"

  echo "完成: $OUT_DIR/$2"
}

# 编译所有服务
build_one "server"          "main_server"
build_one "stock_server"    "stock_server"
build_one "meal_server"     "meal_server"
build_one "language_server" "language_server"
build_one "lead_server"     "lead_server"
build_one "llm_server"      "llm_server"
build_one "chess_server"    "chess_server"
build_one "video_server"    "video_server"

echo ""
echo "========================================"
echo "全量编译完成！所有产物已输出到：$OUT_DIR"
echo "========================================"
ls -lh "$OUT_DIR"