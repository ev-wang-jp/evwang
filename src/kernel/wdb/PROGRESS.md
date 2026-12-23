# wdb -- W 语言调试器

> CDB (Console Debugger) 的 W 语言实现，用于调试 W 语言编译的原生程序。

## 设计目标

- 命令行交互式调试器，体验对标 WinDbg/CDB
- **跨平台**：调试 W 编译器产出的 PE（Windows）/ ELF（Linux）原生可执行文件
- 支持源码级断点（基于编译器输出的 `.line` 行号注释）

## 架构

W 层定义平台无关标准抽象，平台差异下沉到 C shim（遵循项目"W 层不感知平台"哲学）：

```
wdb/
├── src/
│   ├── main.w        # 命令循环 + 分派 + 事件循环 (run/step/step-over/step-out)
│   ├── debugger.w    # 跨平台后端抽象层（标准事件码/异常码/续行状态 + @extern）
│   ├── breakpoint.w  # INT3 软件断点（设/禁/启/清 + 命中恢复-单步-重插）
│   ├── mem.w         # 内存读写（db/dw/dd/dq/da + eb/ew/ed/eq）
│   ├── regs.w        # 标准寄存器快照（18 个 w64，按名读写 r rax / r rax=val）
│   ├── disasm.w      # x86_64 反汇编（REX/ModRM/call-jmp 目标计算）
│   ├── expr.w        # CDB 风格表达式求值（hex/符号/寄存器/解引用 +/-偏移）
│   ├── symbol.w      # 运行时符号表（注册/查找/通配列出）
│   ├── stack.w       # 调用栈回溯（RBP 帧链 + 符号化，支持 k/kb/kp/kv）
│   └── flags.w       # EFLAGS 标志位解析（rfl 命令）
├── shim/             # 平台后端 C 实现（按平台选择链接，待实现）
│   ├── debug_shim_win.c    # Win32 Debug API（CreateProcess/WaitForDebugEvent/RPM/WPM/GetThreadContext）
│   └── debug_shim_linux.c  # Linux ptrace（fork+execve+TRACEME/waitpid/PEEKTEXT/GETREGS）
└── PROGRESS.md
```

### 跨平台翻译约定

| W 层标准抽象 | Windows 后端 | Linux 后端 |
|-------------|-------------|-----------|
| `DBK_EVENT_EXCEPTION` | DEBUG_EVENT dwDebugEventCode==EXCEPTION_DEBUG_EVENT | waitpid 返回 WIFSTOPPED + WSTOPSIG |
| `EXC_BREAKPOINT` | EXCEPTION_BREAKPOINT(0x80000003) | SIGTRAP |
| `EXC_SINGLE_STEP` | EXCEPTION_SINGLE_STEP(0x80000004) | SIGTRAP(PTRACE_SINGLESTEP) |
| `EXC_ACCESS_VIOLATION` | EXCEPTION_ACCESS_VIOLATION(0xC0000005) | SIGSEGV |
| `DBK_CONTINUE` | ContinueDebugEvent(DBG_CONTINUE) | ptrace(PTRACE_CONT) |
| `DBK_STEP` | 置 EFLAGS.TF + ContinueDebugEvent | ptrace(PTRACE_SINGLESTEP) |
| `dbg_get_context` | GetThreadContext → 翻译到 18 寄存器快照 | ptrace(GETREGS) → 翻译到 18 寄存器快照 |
| `dbg_read_mem` | ReadProcessMemory | ptrace(PTRACE_PEEKDATA) |

## 核心机制

| 功能 | 实现方式 | 状态 |
|------|---------|------|
| 进程创建 | shim 翻译：Win=CreateProcess+DEBUG_ONLY_THIS_PROCESS, Linux=fork+execve+PTRACE_TRACEME | W 层完成（@extern 待 shim） |
| 断点 | 写入 INT3 (0xCC)，命中后恢复+单步越过+重写 | W 层完成 |
| 单步 | 标准 RFLAGS.TF 位（Win=SetThreadContext, Linux=PTRACE_SINGLESTEP） | W 层完成 |
| 继续 | shim 翻译：Win=ContinueDebugEvent, Linux=PTRACE_CONT | W 层完成 |
| 寄存器 | 18 个 w64 标准快照（shim 翻译 CONTEXT / user_regs_struct） | W 层完成 |
| 内存 | shim 翻译：Win=RPM/WPM, Linux=PTRACE_PEEKTEXT/POKETEXT | W 层完成 |
| 反汇编 | REX 前缀 + 常见操作码识别 | 简化版 |
| 事件循环 | dbg_poll 分发标准事件码 | W 层完成 |
| 源码映射 | 编译期 `.line` 注释 | 待接入 |

## 命令清单（全部已在 W 层实现）

| 命令 | 语法 | 功能 |
|------|------|------|
| `bp` | `bp <expr>` | 设断点（支持符号/寄存器/hex，如 `bp main+0x20`） |
| `bd` | `bd <idx>` | 禁用断点 |
| `bc` | `bc <idx>` / `bc *` | 清除断点 / 清除全部 |
| `be` | `be <idx>` | 启用断点 |
| `bm` | `bm <pat>` | 按符号模式批量设断点（如 `bm main*`） |
| `bl` | `bl` | 列断点 |
| `u` | `u <expr> [n]` | 反汇编 n 条（默认从 rip，10 条） |
| `ub` | `ub <expr> [n]` | 反汇编地址之前的指令 |
| `uf` | `uf <expr>` | 反汇编整个函数（到 ret） |
| `r` | `r` / `r <reg>` / `r <reg>=<val>` | 读全部 / 读单个 / 写寄存器 |
| `rfl` | `rfl` | 显示 EFLAGS 标志位（CF/PF/AF/ZF/SF/TF/IF/DF/OF） |
| `db` | `db <expr> [len]` | 字节 dump（hex + ASCII） |
| `dw` | `dw <expr> [len]` | word dump |
| `dd` | `dd <expr> [len]` | dword dump |
| `dq` | `dq <expr> [len]` | qword dump |
| `da` | `da <expr>` | ASCII 字符串 dump |
| `du` | `du <expr>` | Unicode (UTF-16LE) 字符串 dump |
| `eb` | `eb <expr> <v> [<v>...]` | 写字节（支持多值） |
| `ew` | `ew <expr> <v> [<v>...]` | 写字（支持多值） |
| `ed` | `ed <expr> <v> [<v>...]` | 写 dword（支持多值） |
| `eq` | `eq <expr> <v> [<v>...]` | 写 qword（支持多值） |
| `g` | `g` / `g <expr>` | 运行 / 运行到指定地址 |
| `gc` | `gc` | 继续 |
| `t` | `t` | 单步进入（step into） |
| `p` | `p` | 单步越过（step over，跳过 call） |
| `gu` | `gu` | 步出当前函数（step out） |
| `k` | `k` | 调用栈回溯（符号化） |
| `kb` | `kb` | 栈回溯 + 前 3 个栈参数 |
| `kp` | `kp` | 栈回溯 + 寄存器参数（rcx/rdx/r8/r9） |
| `kv` | `kv` | 栈回溯 + 帧指针 (rbp) |
| `?` | `? <expr>` | 求值表达式并打印 |
| `x` | `x <pat>` | 查找符号（支持末尾 `*` 通配） |
| `lm` | `lm` | 列出模块/符号数 |
| `sym` | `sym <name> <addr>` | 手动注册符号 |
| `.echo` | `.echo <text>` | 回显文本 |
| `.cls` | `.cls` | 清屏 |
| `.reload` | `.reload` | 重新加载符号（框架） |
| `~` | `~` | 列线程（框架） |
| `\|` | `\|` | 列进程（框架） |
| `!dr` | `!dr` | 调试寄存器（框架，硬件断点） |
| `q` | `q` | 退出 |
| `qd` | `qd` | 分离并退出（框架） |
| `;` | `cmd1; cmd2` | 命令分隔符（一行执行多条） |
| `<enter>` | | 重复上一条命令 |

## 未完成（仅平台绑定侧，W 层逻辑已闭环）

- [ ] `shim/debug_shim_win.c`：Win32 后端（CreateProcess+DEBUG_ONLY_THIS_PROCESS / WaitForDebugEvent / ContinueDebugEvent / ReadProcessMemory / WriteProcessMemory / GetThreadContext / SetThreadContext，把原生格式翻译成 W 层标准抽象）
- [ ] `shim/debug_shim_linux.c`：Linux 后端（fork+execve+PTRACE_TRACEME / waitpid / ptrace(PTRACE_CONT/SINGLESTEP) / PTRACE_PEEKDATA/POKEDATA / PTRACE_GETREGS/SETREGS，把 signal / user_regs_struct 翻译成 W 层标准抽象）
- [ ] 构建脚本按平台选择链接对应 shim（参考 `_runtime_shim.c` 的 `#ifdef` 模式）
- [ ] 源码级断点 (行号 → 地址映射表)
- [ ] 符号表自动解析 (PE: 自生成符号 / ELF: .symtab)，启动时自动填入 `symbol.w`
- [ ] 数据断点 (硬件断点 DR0-DR3)