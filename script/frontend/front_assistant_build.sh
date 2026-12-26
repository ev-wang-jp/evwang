#!/usr/bin/env bash
# 编译 PC 助手（src/frontend/assistant，Qt6 桌面端）。
# 最终产物: output/frontend/assistant/（含 assistant(.exe) 与 tools/，构建中间目录自动清理）
# 依赖: cmake / Qt6 Widgets Network SerialPort Sql Multimedia MultimediaWidgets / 平台编译器
# 用法: bash script/frontend/front_assistant_build.sh [-e online|offline]
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
ASSISTANT_DIR="$PROJECT_ROOT/src/frontend/assistant"
BUILD_DIR="$ASSISTANT_DIR/build"
OUT_DIR="$PROJECT_ROOT/output/frontend/assistant"

EDITION="online"
if [[ "$#" -ge 2 && "$1" == "-e" ]]; then
  EDITION="$2"
  shift 2
fi

echo "==> 编译 PC 助手（edition=$EDITION）"
cmake -S "$ASSISTANT_DIR" -B "$BUILD_DIR" \
  -DCMAKE_BUILD_TYPE=Release -DASSISTANT_EDITION="$EDITION"
cmake --build "$BUILD_DIR" --target assistant -j"$(nproc)"

BIN=""
for c in "$BUILD_DIR/assistant" "$BUILD_DIR/Release/assistant.exe" "$BUILD_DIR/Debug/assistant.exe" "$BUILD_DIR/assistant.exe"; do
  if [ -f "$c" ]; then BIN="$c"; break; fi
done
if [ -z "$BIN" ]; then
  echo "错误: 产物缺失（assistant/assistant.exe 均未找到）" >&2
  exit 1
fi

echo "==> 发布最终产物 -> output/frontend/assistant/"
rm -rf "$OUT_DIR"
mkdir -p "$OUT_DIR"
cp "$BIN" "$OUT_DIR/"
# POST_BUILD 会把 tools/ 复制到可执行文件所在目录，一同发布
if [ -d "$(dirname "$BIN")/tools" ]; then
  cp -r "$(dirname "$BIN")/tools" "$OUT_DIR/tools"
fi

# sshaskpass 辅助程序（Windows OpenSSH 密码注入必需，仅 WIN32 目标会生成）
ASK=""
for c in "$BUILD_DIR/sshaskpass" "$BUILD_DIR/Release/sshaskpass.exe" "$BUILD_DIR/Debug/sshaskpass.exe" "$BUILD_DIR/sshaskpass.exe"; do
  if [ -f "$c" ]; then ASK="$c"; break; fi
done
if [ -n "$ASK" ]; then
  cp "$ASK" "$OUT_DIR/"
fi

echo "==> 清理中间产物（$BUILD_DIR）"
rm -rf "$BUILD_DIR"

echo "完成: $OUT_DIR"