#!/usr/bin/env bash
# 打包获客查询Agent Python Web应用（src/frontend/leadapp）。
# 最终产物: output/frontend/leadapp/（app.py + crawler.py + templates/ + static/ + requirements.txt）
# 依赖: python3 / pip
# 用法: bash script/frontend/front_leadapp_build.sh
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
LEADAPP_DIR="$PROJECT_ROOT/src/frontend/leadapp"
OUT_DIR="$PROJECT_ROOT/output/frontend/leadapp"

if ! command -v python3 >/dev/null 2>&1; then
  echo "错误: 需要 python3" >&2
  exit 1
fi

if [ ! -d "$LEADAPP_DIR" ]; then
  echo "错误: 未找到 leadapp 目录 $LEADAPP_DIR" >&2
  exit 1
fi

echo "==> 打包 LeadApp Python Web 应用"
cd "$LEADAPP_DIR"

echo "==> 发布最终产物 -> output/frontend/leadapp/"
rm -rf "$OUT_DIR"
mkdir -p "$OUT_DIR"

cp "$LEADAPP_DIR/app.py" "$OUT_DIR/"
cp "$LEADAPP_DIR/crawler.py" "$OUT_DIR/"
cp "$LEADAPP_DIR/requirements.txt" "$OUT_DIR/"
cp -r "$LEADAPP_DIR/templates" "$OUT_DIR/"
cp -r "$LEADAPP_DIR/static" "$OUT_DIR/"

if [ -d "$LEADAPP_DIR/cookies" ]; then
  mkdir -p "$OUT_DIR/cookies"
fi

echo "==> 清理临时文件"
find "$OUT_DIR" -type d -name "__pycache__" -exec rm -rf {} + 2>/dev/null || true
find "$OUT_DIR" -type f -name "*.pyc" -delete 2>/dev/null || true

echo "完成: $OUT_DIR"
echo "部署: pip install -r requirements.txt && python app.py"