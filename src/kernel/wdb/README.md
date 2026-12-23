# wdb -- W Language Debugger

CDB (Console Debugger) 的 W 语言实现，用于调试 W 语言编译的原生程序。

## 快速开始

```bash
# 构建（需要 wlang 编译器）
.\build.ps1

# 运行
.\build\wdb.exe target.exe
```

## 命令

| 命令 | 语法 | 功能 |
|------|------|------|
| `bp` | `bp <addr>` | 设置断点 |
| `bd` | `bd <index>` | 清除断点 |
| `bl` | `bl` | 列出断点 |
| `u` | `u <addr> [count]` | 反汇编 |
| `r` | `r` | 显示寄存器 |
| `db` | `db <addr> [len]` | dump 内存 |
| `g` | `g` | 运行到断点 |
| `t` | `t` | 单步 |
| `gu` | `gu` | 继续执行 |
| `q` | `q` | 退出 |

## 项目结构

```
wdb/
├── src/
│   ├── main.w        # 命令循环与分派
│   ├── breakpoint.w  # INT3 软件断点
│   ├── disasm.w      # x86_64 反汇编
│   ├── regs.w         # 寄存器读写
│   └── mem.w         # 内存读写
├── build.ps1         # 构建脚本
├── README.md         # 本文件
└── PROGRESS.md       # 开发进度
```

## 依赖

- [wlang 编译器](../compiler/) — 用于编译 W 源码
- Windows 10+ — 目标平台（使用 Win32 Debug API）

## 许可证

MIT