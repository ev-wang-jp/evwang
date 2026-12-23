# wdb -- W 语言调试器

> CDB (Console Debugger) 的 W 语言实现，用于调试 W 语言编译的原生程序。

## 设计目标

- 命令行交互式调试器，体验对标 WinDbg/CDB
- 调试 W 编译器产出的 PE/ELF 原生可执行文件
- 支持源码级断点（基于编译器输出的 `.line` 行号注释）

## 架构

```
wdb/
├── src/
│   ├── main.w        # 命令循环 + 分派
│   ├── breakpoint.w  # INT3 软件断点
│   ├── disasm.w      # x86_64 反汇编
│   ├── regs.w         # 寄存器读写
│   └── mem.w          # 内存读写 (RPM/WPM)
└── PROGRESS.md
```

## 核心机制

| 功能 | 实现方式 | 状态 |
|------|---------|------|
| 进程创建 | CreateProcess + DEBUG_ONLY_THIS_PROCESS | 框架 |
| 断点 | 写入 INT3 (0xCC)，命中后恢复 | 框架 |
| 单步 | 设置 TF 标志位 | 待实现 |
| 继续 | ContinueDebugEvent | 待实现 |
| 寄存器 | Get/SetThreadContext | 框架 |
| 内存 | Read/WriteProcessMemory | 框架 |
| 反汇编 | 操作码表 | 简化版 |
| 源码映射 | 编译期 `.line` 注释 | 待接入 |

## 命令清单

| 命令 | 语法 | 功能 |
|------|------|------|
| `bp` | `bp <addr>` | 设断点 |
| `bd` | `bd <index>` | 清断点 |
| `bl` | `bl` | 列断点 |
| `u` | `u <addr> [count]` | 反汇编 |
| `r` | `r` | 显示寄存器 |
| `db` | `db <addr> [len]` | dump 内存 |
| `g` | `g` | 运行 |
| `t` | `t` | 单步 |
| `gu` | `gu` | 继续 |
| `q` | `q` | 退出 |

## 未完成

- [ ] Windows Debug API 完整接入 (WaitForDebugEvent 循环)
- [ ] 源码级断点 (行号 → 地址映射表)
- [ ] 符号表解析 (PDB / 自生成符号)
- [ ] 表达式求值 (`bp main+0x20`)
- [ ] 调用栈回溯
- [ ] 数据断点 (硬件断点 DR0-DR3)
- [ ] ELF 目标支持 (Linux)