#!/usr/bin/env bash
# 编译工厂通讯（src/frontend/factory-com，uni-app 单工程双端）。
# 管理端不再是浏览器网页，而是桌面上位机程序（Electron 打包）：
#   - desktop  桌面上位机（免安装目录，内含 厂讯.exe 与管理端界面，由 host + Electron 打包）
#   - app      安卓客户端（App 资源包，导入 HBuilderX 云打包生成 APK）
# 最终产物: output/frontend/factory-com/（desktop/ 与 app/ 两目录，构建中间目录自动清理）
# 依赖: node / npm
# 用法: bash script/frontend/front_factory_build.sh
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
COM_DIR="$PROJECT_ROOT/src/frontend/factory-com"
OUT_DIR="$PROJECT_ROOT/output/frontend/factory-com"

if ! command -v node >/dev/null 2>&1 || ! command -v npm >/dev/null 2>&1; then
  echo "错误: 需要 node/npm" >&2
  exit 1
fi

echo "==> 安装依赖（factory-com）"
cd "$COM_DIR"
npm install

echo "==> 编译管理端界面（H5 页面，作为桌面上位机的界面资源）"
npm run build:h5

echo "==> 编译客户端（安卓 App 资源包）"
npm run build:app

if [ ! -d "$COM_DIR/dist/build/h5" ] || [ ! -d "$COM_DIR/dist/build/app" ]; then
  echo "错误: 构建产物缺失（dist/build/h5 或 dist/build/app）" >&2
  exit 1
fi

echo "==> 打包桌面上位机（Electron，免安装目录）"
export ELECTRON_MIRROR="${ELECTRON_MIRROR:-https://npmmirror.com/mirrors/electron/}"
export ELECTRON_BUILDER_BINARIES_MIRROR="${ELECTRON_BUILDER_BINARIES_MIRROR:-https://npmmirror.com/mirrors/electron-builder-binaries/}"
npm run build:desktop

# electron-builder 的 dir 目标会生成 win-unpacked/ 子目录，将其平铺为 desktop/ 主目录
if [ -d "$OUT_DIR/desktop/win-unpacked" ]; then
  mv "$OUT_DIR/desktop/win-unpacked" "$OUT_DIR/desktop.tmp"
  rm -rf "$OUT_DIR/desktop"
  mv "$OUT_DIR/desktop.tmp" "$OUT_DIR/desktop"
fi

if [ ! -d "$OUT_DIR/desktop" ]; then
  echo "错误: 桌面上位机打包结果缺失（output/frontend/factory-com/desktop）" >&2
  exit 1
fi

echo "==> 发布最终产物 -> output/frontend/factory-com/"
mkdir -p "$OUT_DIR/app"
cp -r "$COM_DIR/dist/build/app/." "$OUT_DIR/app/"

echo "==> 清理中间产物（dist/）"
rm -rf "$COM_DIR/dist"

echo "完成: $OUT_DIR"
echo "   desktop/  桌面上位机（免安装目录，双击 厂讯.exe 启动）"
echo "   app/      安卓客户端资源包：导入 HBuilderX -> 发行 -> 原生 App-云打包 生成 APK"