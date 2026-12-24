#!/bin/bash
# kernel_wdb_build.sh
# W 调试器构建脚本（Linux）
#
# Usage:
#   bash script/kernel/kernel_wdb_build.sh [--clean]
#
# Dependency:
#   output/kernel/wlang_bootstrap      (run kernel_assemble_build.sh first)
#   gcc                                  用于编译 shim/debug_shim_linux.c
#
# Flow:
#   1. wlang 编译 src/kernel/wdb/src/main.w -> wdb.o
#   2. gcc 编译 shim/debug_shim_linux.c -> debug_shim_linux.o
#   3. gcc 链接 wdb.o + debug_shim_linux.o -> wdb
#
# Final artifact:
#   output/kernel/wdb/wdb

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$(dirname "$SCRIPT_DIR")")"
OUT_DIR="$PROJECT_ROOT/output/kernel/wdb"

# --- clean ---
if [ "$1" = "--clean" ]; then
    echo "==> clean: removing $OUT_DIR"
    rm -rf "$OUT_DIR"
    echo "==> clean done"
    exit 0
fi

WLANG="$PROJECT_ROOT/output/kernel/wlang_bootstrap"
if [ ! -x "$WLANG" ]; then
    echo "error: compiler not found: $WLANG" >&2
    echo "       run first: bash script/kernel/kernel_assemble_build.sh" >&2
    exit 1
fi

mkdir -p "$OUT_DIR"

SRC_DIR="$PROJECT_ROOT/src/kernel/wdb/src"
SHIM_DIR="$PROJECT_ROOT/src/kernel/wdb/shim"
SRC_MAIN="$SRC_DIR/main.w"
SHIM_C="$SHIM_DIR/debug_shim_linux.c"
WDB_OBJ="$OUT_DIR/wdb.o"
SHIM_OBJ="$OUT_DIR/debug_shim_linux.o"
OUT_BIN="$OUT_DIR/wdb"

if [ ! -f "$SRC_MAIN" ]; then
    echo "error: missing source: $SRC_MAIN" >&2
    exit 1
fi
if [ ! -f "$SHIM_C" ]; then
    echo "error: missing shim: $SHIM_C" >&2
    exit 1
fi

# --- 1. wlang 编译 W 代码 -> wdb.o ---
echo "==> [1/3] wlang compile main.w -> wdb.o"
(cd "$SRC_DIR" && "$WLANG" "$SRC_MAIN" -c -o "$WDB_OBJ")

# --- 2. gcc 编译 Linux shim ---
echo "==> [2/3] gcc compile debug_shim_linux.c -> debug_shim_linux.o"
gcc -O2 -c -o "$SHIM_OBJ" "$SHIM_C"

# --- 3. 链接 ---
echo "==> [3/3] gcc link wdb.o + debug_shim_linux.o -> wdb"
gcc -o "$OUT_BIN" "$WDB_OBJ" "$SHIM_OBJ"

echo ""
echo "==> done:"
echo "   $OUT_BIN ($(stat -c%s "$OUT_BIN") bytes)"
