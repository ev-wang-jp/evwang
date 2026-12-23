#!/usr/bin/env bash
# 编译 Web 前端（src/frontend/web）。
# 最终产物: output/frontend/web/（dist 内容，构建中间目录自动清理）
# 依赖: node / npm
# 用法: bash script/frontend/front_web_build.sh
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
WEB_DIR="$PROJECT_ROOT/src/frontend/web"
OUT_DIR="$PROJECT_ROOT/output/frontend/web"

if ! command -v node >/dev/null 2>&1 || ! command -v npm >/dev/null 2>&1; then
  echo "错误: 需要 node/npm" >&2
  exit 1
fi

echo "==> 编译 Web 前端"
cd "$WEB_DIR"
npm install
npm run build

if [ ! -d "$WEB_DIR/dist" ]; then
  echo "错误: 前端产物缺失 $WEB_DIR/dist" >&2
  exit 1
fi

echo "==> 发布最终产物 -> output/frontend/web/"
rm -rf "$OUT_DIR"
mkdir -p "$OUT_DIR"
cp -r "$WEB_DIR/dist/." "$OUT_DIR/"

echo "==> 清理中间产物（dist/）"
rm -rf "$WEB_DIR/dist"

echo "完成: $OUT_DIR"