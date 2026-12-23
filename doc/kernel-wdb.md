# wdb -- W 语言调试器

wdb 是 **CDB (Console Debugger)** 的 W 语言实现，用 W 语言编写、调试 W 语言编译的
原生程序。命令集与交互行为对标 WinDbg/CDB（`bp/u/r/db/g/t/k/x` 全套），
**跨平台**设计：同一份 W 代码调试 Windows (PE) 与 Linux (ELF) 目标，平台差异全部
下沉到 C shim，W 层不感知目标操作系统。

由 wlang 编译器编译为原生可执行文件 `wdb.exe` / `wdb`，自身不含 C 运行时调试逻辑。

---

## 目录结构

```
src/kernel/wdb/
├── src/
│   ├── main.w          ← 主入口：命令循环 + 分词 + 分派 + 事件循环
│   ├── debugger.w      ← 跨平台后端抽象层（标准事件码/异常码/续行状态 + @extern 声明）
│   ├── breakpoint.w    ← INT3 软件断点（设/禁/启/清 + 命中"恢复-单步-重插"流程）
│   ├── mem.w           ← 内存读写（db/dw/dd/dq/da/du + eb/ew/ed/eq 多值写）
│   ├── regs.w          ← 标准寄存器快照（18 个 w64，按名读写 r rax / r rax=val）
│   ├── disasm.w        ← x86_64 反汇编（REX/ModRM/call-jmp 目标计算 + ub/uf）
│   ├── expr.w          ← CDB 风格表达式求值（hex/符号/寄存器/解引用 +/-偏移）
│   ├── symbol.w        ← 运行时符号表（注册/查找/末尾 * 通配列出）
│   ├── stack.w         ← 调用栈回溯（RBP 帧链 + 符号化，k/kb/kp/kv 四变体）
│   └── flags.w         ← EFLAGS 标志位解析（rfl 命令）
├── shim/               ← 平台后端 C 实现（按平台选择链接，待实现）
│   ├── debug_shim_win.c    # Win32 Debug API（CreateProcess/WaitForDebugEvent/RPM/WPM/GetThreadContext）
│   └── debug_shim_linux.c   # Linux ptrace（fork+execve+TRACEME/waitpid/PEEKTEXT/GETREGS）
├── build.ps1           ← 构建脚本（基于 $PSScriptRoot 相对路径，可在任意目录运行）
├── README.md           ← 简版说明
└── PROGRESS.md         ← 开发进度
```

---

## 架构分层

wdb 严格遵循"W 层不感知平台"哲学，分三层：

```
┌──────────────────────────────────────────────────────────────────┐
│  命令层     main.w          命令分词 / 分派 / 事件循环 / 提示符    │
├──────────────────────────────────────────────────────────────────┤
│  调试核心   breakpoint / mem / regs / disasm / expr / symbol      │
│            stack / flags     纯逻辑，只调 debugger.w 的抽象 API   │
├──────────────────────────────────────────────────────────────────┤
│  平台抽象   debugger.w       标准事件码 EXC_* / 续行状态          │
│            DBK_CONTINUE / DBK_STEP + @extern 声明                │
├──────────────────────────────────────────────────────────────────┤
│  平台后端   shim/debug_shim_win.c  /  shim/debug_shim_linux.c    │
│            把 Win32 Debug API / ptrace 翻译成标准抽象            │
└──────────────────────────────────────────────────────────────────┘
```

层间单向依赖：命令层 → 调试核心 → 平台抽象 → 平台后端。
**W 层（前三层）完全不出现 `CONTEXT`、`ptrace`、`WAIT_DEBUG_EVENT` 等平台类型**，
寄存器统一为 18 槽 w64 数组（`REG_RAX`..`REG_RFLAGS`），由 shim 负责翻译
`CONTEXT` / `user_regs_struct`。

### 各模块职责

| 模块 | 主要 API | 说明 |
|------|---------|------|
| main.w | `dispatch` / `run` / `step` / `print_prompt` | 命令分派（长命令优先匹配）、`;` 命令分隔符拆分、空回车重复 |
| debugger.w | `dbg_start` / `dbg_poll` / `dbg_resume` / `dbg_read_byte` / `dbg_write_byte` / `dbg_read_bytes` | 高层封装 + `@extern` 平台函数声明 + 全局 pid/tid |
| breakpoint.w | `bp_set/bp_clear/bp_disable/bp_enable/bp_reinsert/bp_check_hit/bp_list/bp_clear_all` | 最大 64 个断点，记录原字节 |
| mem.w | `mem_dump_byte/word/dword/qword/ascii/unicode` / `mem_write/word/dword/qword` | CDB 格式 hex dump 行 |
| regs.w | `regs_update` / `ctx_read_reg` / `ctx_write_reg` / `regs_set` / `regs_dump` / `regs_set_trap` / `regs_clear_trap` | 18 槽标准快照，按名索引 |
| disasm.w | `disasm` / `disasm_one` / `disasm_backward` / `disasm_function` / `disasm_one_len` | REX + ModRM 解码，call/jmp rel32 目标计算 |
| expr.w | `eval_expr` | `0x401000` / `main+0x20` / `rsp-0x8` / `*0x401000` |
| symbol.w | `sym_add` / `sym_lookup` / `sym_list` / `sym_match` | 末尾 `*` 通配 |
| stack.w | `stack_walk` / `stack_walk_mode` | RBP 帧链，返回地址"最接近符号+偏移" |
| flags.w | `flags_dump` / `flags_set` | CF/PF/AF/ZF/SF/TF/IF/DF/OF 展开 |

---

## 已实现命令（40+，对标 CDB）

| 类别 | 命令 | 语法 | 功能 |
|------|------|------|------|
| 断点 | `bp` | `bp <expr>` | 设断点（`bp main+0x20` / `bp 0x401000`） |
| | `bd` / `be` | `<idx>` | 禁用 / 启用断点 |
| | `bc` | `<idx>` / `bc *` | 清除单个 / 全部 |
| | `bm` | `<pat>` | 按符号模式批量设断点（`bm main*`） |
| | `bl` | | 列断点 |
| 反汇编 | `u` | `<expr> [n]` | 反汇编 n 条（默认 rip，10 条） |
| | `ub` | `<expr> [n]` | 反汇编地址之前的指令（变长对齐扫描） |
| | `uf` | `<expr>` | 反汇编整个函数（到 ret） |
| 寄存器 | `r` | / `r <reg>` / `r <reg>=<val>` | 读全部 / 读单个 / 写 |
| | `rfl` | | EFLAGS 标志位展开 |
| 内存查看 | `db/dw/dd/dq` | `<expr> [len]` | 字节/字/dword/qword dump |
| | `da` / `du` | `<expr>` | ASCII / UTF-16LE 字符串 |
| 内存写入 | `eb/ew/ed/eq` | `<expr> <v> [<v>...]` | 多值依次写入 |
| 运行控制 | `g` | / `g <expr>` | 运行 / 运行到地址 |
| | `gc` | | 继续 |
| | `t` / `p` | | 单步进入 / 单步越过（call 设临时断点） |
| | `gu` | | 步出（读 `[rbp+8]` 设临时断点） |
| 栈回溯 | `k` / `kb` / `kp` / `kv` | | 简洁 / 带 3 栈参 / 带寄存器参 / 带帧指针 |
| 表达式 | `?` | `<expr>` | 求值并打印（hex + decimal） |
| 符号 | `x` | `<pat>` | 查符号（`x main*`） |
| | `lm` | | 列模块/符号数 |
| | `sym` | `<name> <addr>` | 手动注册符号 |
| 元命令 | `.echo` / `.cls` / `.reload` | | 回显 / 清屏 / 重载符号 |
| 框架 | `~` / `\|` / `!dr` | | 列线程 / 列进程 / 调试寄存器（shim 依赖） |
| 退出 | `q` / `qd` | | 退出 / 分离退出 |
| 交互 | `cmd1; cmd2` | | 一行多条命令 |
| | `<enter>` | | 重复上一条 |

---

## 跨平台翻译约定

| W 层标准抽象 | Windows 后端 | Linux 后端 |
|-------------|-------------|-----------|
| `DBK_EVENT_EXCEPTION` | DEBUG_EVENT dwDebugEventCode==EXCEPTION_DEBUG_EVENT | waitpid 返回 WIFSTOPPED + WSTOPSIG |
| `EXC_BREAKPOINT` | EXCEPTION_BREAKPOINT(0x80000003) | SIGTRAP |
| `EXC_SINGLE_STEP` | EXCEPTION_SINGLE_STEP(0x80000004) | SIGTRAP(PTRACE_SINGLESTEP) |
| `EXC_ACCESS_VIOLATION` | EXCEPTION_ACCESS_VIOLATION(0xC0000005) | SIGSEGV |
| `DBK_CONTINUE` | ContinueDebugEvent(DBG_CONTINUE) | ptrace(PTRACE_CONT) |
| `DBK_STEP` | 置 EFLAGS.TF + ContinueDebugEvent | ptrace(PTRACE_SINGLESTEP) |
| `dbg_get_context` | GetThreadContext → 18 寄存器快照 | ptrace(GETREGS) → 18 寄存器快照 |
| `dbg_read_mem` | ReadProcessMemory | ptrace(PTRACE_PEEKTEXT) |

---

## 核心机制

### INT3 软件断点标准流程

```
bp_set(addr):
  orig = dbg_read_byte(addr)
  dbg_write_byte(addr, 0xCC)

命中 EXC_BREAKPOINT:
  1. dbg_write_byte(addr, orig)        ← 恢复原字节
  2. RIP -= 1                           ← INT3 自动 +1，回退到断点地址
  3. regs_set_trap()                    ← 置单步标志
  4. 事件循环 run(): 等下一个事件
       └─ EXC_SINGLE_STEP 命中（指令已越过原字节）
  5. dbg_write_byte(addr, 0xCC)        ← 重新插入 INT3
  6. 停住，打印状态，等用户命令（不自动 continue）
```

### 事件循环

- `run()`：`dbg_poll` 循环，分发标准事件码；断点命中走 `handle_bp_hit`，
  单步命中走 step 完成。**断点命中后停住等命令**，不自动继续（避免跑飞）。
- `step()`：`regs_set_trap` 后置单步，事件循环等 `EXC_SINGLE_STEP`，完成后
  `regs_clear_trap` 停住 dump 寄存器。

---

## 对编译器（wlang）的需求

> 本节定义 wdb 正常工作所需的编译器侧支持。当前编译器状态见
> [kernel-assemble.md](kernel-assemble.md) 第十七节「待完成」。

wdb 的 W 层逻辑已闭环，但**源码级断点、符号自动解析、模块列表**三项依赖编译器
在目标产物中输出调试元数据。以下是具体需求，按优先级排列：

### P0 — 符号表导出（阻塞 `bm` / `uf` / 符号化 `k`）

**需求**：编译器在 PE/ELF 产物中保留**所有顶层函数**的符号表（函数名 → 代码 RVA），
或编译时单独输出 `.sym` 文件（文本格式：`name addr` 每行一条）。

**现状**：编译器仅 `@export` 标记的函数出现在导出表；普通函数符号被丢弃。
wdb 的 `symbol.w` 目前只能靠 `sym <name> <addr>` 手动注册。

**目标格式**（编译开关 `-g` 输出）：

```
# output/xxx.exe.sym
main        0x401000
init        0x401020
compute     0x401060
```

wdb 启动时读入同目录 `.sym` 自动填入 `sym_add`，`bm main*`、`uf`、栈回溯
符号化即刻可用。

### P1 — 行号映射（阻塞源码级断点 `bp file:line`）

**需求**：编译器输出行号表（DWARF `.line` 段，或简化文本 `.line` 文件）：
源码文件、行号 → 起始/结束指令地址范围。

**现状**：编译器 PROGRESS 标记「DWARF/PDB 调试信息」为未完成（预估 1-2 月），
当前仅源码内注释式行号，无产物映射。

**目标格式**（简化版足够 wdb 用）：

```
# output/xxx.exe.line
main.w:42   0x401000..0x40100F
main.w:43   0x401010..0x401019
```

wdb 据此实现 `bp main.w:42` → 查行号表 → 在范围首地址设断点。

### P2 — 入口点与模块段信息（阻塞 `lm` 自动列模块）

**需求**：编译器在产物 header 或 `.meta` 文件中输出：
- 入口点（`main` / `@noReturn` 函数）地址
- `.text` / `.data` / `.bss` 段基址与大小
- 镜像基址（PE ImageBase / ELF p_vaddr）

wdb 的 `lm` 命令据此列出模块名、范围、入口地址，对标 CDB `lm`。

### P3 — 调试编译开关 `-g`（影响断点落点质量）

**需求**：`-g` 下：
- 关闭破坏性优化（内联、跨过程消除、死代码移动），确保每条源语句对应可命中断点的指令
- 保留符号表与行号表（P0/P1）
- 不做寄存器复用优化干扰 `r` 命令观察局部变量

**现状**：编译器已有优化 pass（常量折叠、内联、CSE、LICM、死代码），
需加 `-g` 开关门控。

### P4 — 非 PIE 链接（影响固定地址调试）

**需求**：Windows PE 默认非 PIE 即可；Linux 下需 `-no-pie` 或输出带
`PT_LOAD` 绝对地址的 ELF，否则 wdb 的地址计算（基于符号 RVA）会与动态偏移脱节。

---

## 构建

```bash
# Windows (PowerShell)
powershell -ExecutionPolicy Bypass -File src/kernel/wdb/build.ps1

# 产物：output/kernel/wdb.exe（由 wlang 编译 10 个 .w 源文件合并而成）
```

- `build.ps1` 基于 `$PSScriptRoot` 推导 wlang 编译器路径，可在任意目录运行。
- 编译命令：`wdb/src/*.w` 经 import 文本级内联合并为单一模块，wlang 编译为原生 PE。
- 平台 shim 暂未链接，当前 W 层代码含 `@extern` 声明待 shim 实现后绑定。

---

## 运行

```bash
# 调试一个 W 编译的目标程序
.\output\kernel\wdb.exe target.exe

wdb> bp main
wdb> g
wdb> k
wdb> db rsp L40
wdb> q
```

---

## 源码位置

| 内容 | 路径 |
|------|------|
| 主入口（命令循环 + 分派） | `src/kernel/wdb/src/main.w` |
| 跨平台抽象层 | `src/kernel/wdb/src/debugger.w` |
| 断点 | `src/kernel/wdb/src/breakpoint.w` |
| 内存读写 | `src/kernel/wdb/src/mem.w` |
| 寄存器 | `src/kernel/wdb/src/regs.w` |
| 反汇编 | `src/kernel/wdb/src/disasm.w` |
| 表达式求值 | `src/kernel/wdb/src/expr.w` |
| 符号表 | `src/kernel/wdb/src/symbol.w` |
| 栈回溯 | `src/kernel/wdb/src/stack.w` |
| 标志位 | `src/kernel/wdb/src/flags.w` |
| 平台 shim（待实现） | `src/kernel/wdb/shim/debug_shim_win.c` / `debug_shim_linux.c` |
| W 语言编译器（依赖） | `src/kernel/compiler/`，文档见 [kernel-assemble.md](kernel-assemble.md) |

---

## 未完成（平台绑定侧，W 层逻辑已闭环）

- [ ] `shim/debug_shim_win.c`：Win32 后端（CreateProcess+DEBUG_ONLY_THIS_PROCESS / WaitForDebugEvent / ContinueDebugEvent / RPM / WPM / GetThreadContext / SetThreadContext）
- [ ] `shim/debug_shim_linux.c`：Linux 后端（fork+execve+PTRACE_TRACEME / waitpid / ptrace(CONT/SINGLESTEP) / PEEKDATA/POKEDATA / GETREGS/SETREGS）
- [ ] 构建脚本按平台选择链接对应 shim
- [ ] 源码级断点（依赖编译器 P1 行号映射）
- [ ] 符号表自动解析（依赖编译器 P0 `.sym` 输出）
- [ ] 硬件数据断点 DR0-DR3（依赖 shim 的调试寄存器访问）