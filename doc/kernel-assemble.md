# W 语言编译器

W（double-u）是**系统级语言**：语法接近 C，**可选 GC / 异常 / 并发**，
面向内核、驱动、系统工具与一般应用，一套源码覆盖裸机与宿主。

---

## 一、构建

```bash
# Windows (MSVC)
powershell -ExecutionPolicy Bypass -File script/kernel/kernel_assemble_build.ps1

# Linux / macOS / WSL (GCC/Clang)
bash script/kernel/kernel_assemble_build.sh
```

构建流程（一次运行自动完成自举）：

1. CMake 编译 C++ **种子编译器** `wlang_win` / `wlang_linux` / `wlang_mac`（仅中间产物）
2. 种子编译器自举编译 `src_w/frontend/parser.w` → 最终**自举编译器**
3. 清理中间产物（`build/` 缓存与种子编译器），只保留最终产物

**最终产物（仅此一个）：**

| 平台 | 产物 |
|------|------|
| Windows | `output/kernel/wlang_bootstrap.exe` |
| Linux / macOS | `output/kernel/wlang_bootstrap` |

> `wlang_bootstrap` 是纯 W 实现的自举编译器（用 `parser.w` 编译自身得到），
> 自带前端 + C 后端 + x86-64 裸机后端，是编译 WOS 内核 / WOSA 应用的实际入口。

编译参数（自举编译器 `wlang_bootstrap`）：

| 参数 | 说明 |
|------|------|
| 默认 | C 后端 → `out.c` |
| `-native` | x86-64 裸机后端：有 `@noReturn` 入口 → flat 内核 `out.bin`（固定 VMA 0x100000）；否则 → 裸机 PE `out.exe` |
| `-app` | WOSA 单文件应用映像 `out.wosa` |
| `-o <out>` | 指定输出文件路径 |
| `-platform win32\|linux\|native` | stdlib 平台目录解析 |

---

## 二、类型系统

11 种内置类型，**不区分平台位宽**：

| 类型 | 说明 | C 映射 |
|------|------|--------|
| `uw8 / uw16 / uw32 / uw64` | 无符号整数 8/16/32/64 位 | `uint8_t / uint16_t / uint32_t / uint64_t` |
| `w8 / w16 / w32 / w64` | 有符号整数 | `int8_t / int16_t / int32_t / int64_t` |
| `wstring` | 字节串（以 `\0` 结尾） | `char*` |
| `wptr` | 通用指针 | `void*` |
| `wvoid` | 无返回 | `void` |

> **没有** float / double / bool（可 `@extern` 绑 C 的）。没有泛型、无继承、无接口。

### 变量声明

```w
w32 counter = 40;
uw64 big = 0x1122334455667788;
uw8 buf[256];           // C 风格静态数组
wptr p = 0;             // 空指针 = 0
```

### 对象（极简 POD）

```w
@packed obj RegBlock {
    uw8  ctrl;
    uw8  stat;
    w32  data;
}
w32 n  = sizeof(RegBlock);       // 编译期常量
w32 off = @of(RegBlock, data);   // 编译期常量
```

---

## 三、运算符

| 优先级 | 类别 | 运算符 |
|--------|------|--------|
| 1 | 成员访问 | `.` `()` `[]` |
| 2 | 一元 | `-` `!` `~` `&`（取函数地址） |
| 3 | 乘除模 | `*` `/` `%` |
| 4 | 加减 | `+` `-` |
| 5 | 移位 | `<<` `>>` |
| 6 | 关系 | `<` `>` `<=` `>=` |
| 7 | 相等 | `==` `!=` |
| 8 | 按位与 | `&` |
| 9 | 按位异或 | `^` |
| 10 | 按位或 | `|` |
| 11 | 逻辑与 | `&&` |
| 12 | 逻辑或 | `||` |
| 13 | 赋值 | `=` |

**没有** `+=`、`++`、`?:`。指针算术按**字节偏移**。

---

## 四、控制流

```w
if (cond) { ... } else { ... }
while (cond) { ... }
return expr;
break; continue;
```

---

## 五、函数

```w
// 普通
w32 add(w32 a, w32 b) { return a + b; }

// 导出（可被外部链接）
@export w32 strlen(wstring s) { ... }

// 外部 C 声明（无函数体，分号结尾）
@extern w32 printf(wstring fmt, ...);
@extern wptr malloc(uw32 size);

// 前向声明（仅原型）
w32 compute(w32 n);
```

**没有**函数重载、没有默认参数、没有命名参数。变参仅 `@extern` 包装 C 变参。

---

## 六、注解（`@` 前缀）

| 注解 | 用途 |
|------|------|
| `@export` | 函数导出为外部符号 |
| `@extern` | 声明外部 C 函数 |
| `@packed` | 对象紧凑布局（无对齐填充） |
| `@noReturn` | 内核入口函数（永不返回） |
| `@interrupt` | 中断处理函数（编译器自动注册到 IDT） |
| `@of(T, field)` | 编译期常量：求 obj 字段偏移 |
| `@const` | 编译期常量变量 |
| `@volatile` | 禁止编译器缓存/合并（MMIO 必需） |

---

## 七、内存安全（`-safe` 编译参数）

### 7.1 自动插入检查

`-safe` 模式下编译器自动：

- **边界检查**：所有 `arr[i]` 生成 `w_bounds_check(len, i, __FILE__, __LINE__)`
- **空指针检查**：所有 `p.field` 和 `mem*(p)` 生成 `w_null_check(p, __FILE__, __LINE__)`
- **安全 mem***：`mem32(addr)` → `w_mem32_read_safe(addr)`（带 null 检查）

### 7.2 unsafe 块

在安全模式里临时关闭检查（裸机寄存器映射、性能关键路径）：

```w
unsafe {
    mem32(0x1000, 0x42);   // 允许任意地址写
    uw32 v = mem32(0x2000); // 不检查空指针
}
```

### 7.3 手动触发现有运行时异常

```w
throw Error.null_ptr;    // = W_EXCEPT_NULL_PTR
throw Error.bounds(arr); // = W_EXCEPT_BOUNDS + 附带值
```

---

## 八、GC（`-safe` 或显式开启）

### 8.1 语法

```w
// 堆分配（GC 托管）
wptr p = gc new RegBlock;
// 或
RegBlock* p = gc new RegBlock;

// 手动触发 GC
gc collect;

// 强制保留（不被 GC 收）
gc pin p;
gc unpin p;

// 栈分配（不进 GC，函数返回即释放，零开销）
RegBlock* p = stack new RegBlock;
```

### 8.2 底层机制

**保守式标记-清除 GC**（`runtime/gc_runtime.c`）：

```
每个 gc 块前面有 16 字节元数据：
┌────────────┬──────────┬──────┬─────────────┬────────┐
│ marked(1B) │ type(1B) │ align│ size(4B)    │ next   │
└────────────┴──────────┴──────┴─────────────┴────────┘
用户可用区从 +16 字节起
```

**roots**：所有 `pin` 的块 + 扫描当前线程栈 + 额外注册的 root。
**自动触发**：累计分配 4KB 后自动 GC（`w_gc_enable_auto`）。
**OOM 兜底**：`malloc` 失败时先强制 GC 再重试。

### 8.3 后续升级路线

保守式 → 精确式（编译器给每个函数生成 frame descriptor，精确标记栈上哪些是指针）→ 分代 GC（小对象用 bump allocator，老对象用标记清除）。

---

## 九、异常（默认开启宿主，`-except`）

### 9.1 语法

```w
// 抛出
fn open_file(wstring path) -> fd {
    fd f = os_open(path);
    if (f < 0) throw Error.io.open_failed;
    return f;
}

// 捕获
fn main() {
    fd f;
    try {
        f = open_file("/etc/passwd");
    } catch e: Error.io.open_failed {
        println("open failed: " + e.value);
        os_exit(1);
    } catch {
        println("unknown error");
    } finally {
        if (f >= 0) os_close(f);
    }
}
```

### 9.2 错误码系统

预定义（`runtime/except_runtime.h`）：

| 常量 | 值 | 说明 |
|------|----|------|
| `Error.ok` | 0 | 正常 |
| `Error.null_ptr` | 1 | 空指针解引用 |
| `Error.bounds` | 2 | 数组越界 |
| `Error.div_zero` | 3 | 除零 |
| `Error.oom` | 4 | 内存耗尽 |
| `Error.io` | 5 | I/O 错误 |
| `Error.unknown` | 9999 | 未分类 |

用户可自定义：

```w
obj Error.my.custom_err { wstring msg; w32 code; }
throw Error.my.custom_err("bad thing", 42);
```

### 9.3 Native（裸机）后端

用 trap 指令 + 中断处理函数实现（`int 0x03` → 异常处理函数 → 查跳回 try 点）。
宿主后端用 `setjmp/longjmp`（`runtime/except_runtime.c`）。

### 9.4 编译器生成代码

```c
/* try { ... } catch e: 2 { ... } */
w_except_buf __eb1;
if (setjmp(__eb1.jb) == 0) {
    w_except_push(&__eb1);
    /* try 体 */
    w_try_exit();
} else if (w_get_code() == 2) {
    w_except_pop();
    /* catch 体，e = w_get_value() */
} else {
    w_except_pop();
    w_throw(w_get_code(), w_get_value(), w_get_file(), w_get_line());  /* 继续传播 */
}
```

---

## 十、并发（`-thread` 编译参数）

### 10.1 goroutine

```w
// 启动
go fn_download(url);

// 带参数（编译器自动打包为 void*）
go fn_worker(job, queue);

// 让出
w_yield();   // runtime.w_yield()
```

### 10.2 channel

```w
// 创建
chan<wstring> ch = chan(10);   // 缓冲 10

// send / recv
ch <- "hello";
wstring msg = <-ch;

// 带超时 select
select {
case msg = <-ch:
    println("got: " + msg);
case after(1000):
    println("timeout");
}
```

### 10.3 mutex

```w
mutex m;
m.lock();
// 临界区
m.unlock();
```

### 10.4 WaitGroup

```w
wg.add(3);
go fn_task1(&wg);
go fn_task2(&wg);
go fn_task3(&wg);
wg.wait();   // 阻塞直到三个都 wg.done()
```

### 10.5 底层实现

**单线程 M:N 调度器**（`runtime/coro_runtime.c`）：
- `ucontext` 做上下文切换，每个 goroutine 64KB 栈
- 一个 OS 线程跑所有协程，无抢占（需要 `yield/send/recv/sleep` 主动让出）
- channel 用环形缓冲 + 等待队列

**后续升级**：多 OS 线程 + work-stealing + 抢占式（定时器中断）。

### 10.6 scheduler_run 入口

宿主程序的 `main` 函数：

```w
@export w32 main() {
    // goroutine 程序：main 本身也是一个 goroutine
    scheduler.run();    // 阻塞直到所有 goroutine done
    return 0;
}
```

非并发程序不用调 `scheduler.run()`，直接跑就行。

---

## 十一、裸机内核专属

### CPU 原语（x86-64 长模式）

```w
uw8  inb(w64 port);   // x86 in al,dx
uw16 inw(w64 port);   // x86 in ax,dx
uw32 inl(w64 port);   // x86 in eax,dx
wvoid outb(w64 port, uw8 v);
wvoid outw(w64 port, uw16 v);
wvoid outl(w64 port, uw32 v);
asm("cli");           // 内联汇编（Intel/NASM 风格）
asm("lgdt [rax]");
pause();              // 轻量灌空
```

### 特权级原语（新增，WOS ring3 切换）

```w
lidt();               // 装载默认 IDT
lgdt();               // 装载默认 GDT（6 段 + TSS）
ltr();                // 装载 TSS 选择子（setup syscall RSP0）
load_cr3(w64 cr3);    // 切换页表（mmu_switch/mmu_restore 底层）
```

### 中断注册

```w
@interrupt wvoid isr_timer() { ... }
// 编译器自动：pusha + call isr_timer + popa + iretq
// DPL=0，ring3 不可直接触发

@interrupt(3) wvoid wos_sys_isr() { ... }   // 或 isr3(wos_sys_isr, 0x80)
// 编译器自动：pusha + call handler + popa + iretq
// DPL=3，用户态可触发（系统调用门）
```

### 上下文切换

```w
Context ctx1, ctx2;   // @packed obj，固定布局
// 手动填 ctx1（栈顶 8 字节 = 退出桩 rip，rip = 任务入口）
swap_ctx(ctx1, ctx2); // 保存当前 GPR + 装载 ctx2 的 GPR 并跳转
context_to(ctx);      // 切到 ctx（首次任务启动用）
```

固定布局：`r15 r14 r13 r12 rbx rbp rsi rdi rip rsp`（每项 uw64）。

### ring3 切换原语

```w
enter_user(w64 user_rip, w64 user_rsp);
// 编译器生成：mov [rsp], user_rsp; mov [rsp+8], user_rip;
//   pushfq; pop rax; bts rax,9; push rax;
//   push USER_DATA_SEL <3>; push user_rsp;
//   push USER_CODE_SEL <3>; push user_rip; iretq

iretq_ret();
// 编译为单一 iretq（用于 syscall handler 返回用户态）

iretq_from(w64 new_rip, w64 new_rsp);
// 在 ring0 堆栈上组装 iretq 帧然后 iretq 离开内核态

saved_reg(w64 slot);  // 从 syscall 保存区读/写用户态寄存器
```

### WOS 用户态系统调用

```w
wos_sys(nr, arg1, arg2, arg3);   // 编译器生成 int 0x80
// 系统调用号：
//   0=exit    1=print   2=read
//   3=cfg_get 4=cfg_set 5=sleep
```

---

## 十二、模块与 import

```w
import std.io;
import std.fs;
import std.net;
import std.os;
import std.time;
import std.log;
import std.db;
import std.str;
import std.json;
import std.wos;      // 仅 WOS 用户态
import std.serial;   // 仅 WOS 内核态
```

**统一查找顺序**：
1. `stdlib/<name>.w`（统一层，跨平台，`@extern` 绑 `_runtime_shim.c`）
2. 当前源码目录 `<name>.w`（用户自定义）

**不再有** `stdlib/linux/` / `stdlib/win32/` / `stdlib/native/` 子目录。
所有平台差异由 `_runtime_shim.c` 条件编译抹平（`#ifdef WLANG_NATIVE` / `#ifdef _WIN32`）。

---

## 十三、统一标准库（16 个 .w 文件）

```
stdlib/
├── _runtime_shim.c     ← 跨平台 C 抹平层（自动注入编译）
├── str.w               纯 W 跨平台
├── math.w              纯 W 跨平台
├── hash.w              纯 W 跨平台（sha256 / hmac / base64 / hex）
├── json.w              纯 W 跨平台
├── mem.w               纯 W 跨平台
├── bit.w               纯 W 跨平台
├── io.w                @extern → shim（puts / putchar / read_line）
├── fs.w                @extern → shim（file_open / file_read / mkdir / dir_list / cwd / ...）
├── net.w               @extern → shim（tcp_socket / connect / listen / accept / ...）
├── os.w                @extern → shim（pid / sleep / exit / env_get / argv / ...）
├── time.w              @extern → shim（now_ms / now_sec / sleep_ms / parse_utc）
├── log.w               @extern → shim（debug / info / warn / error）
├── db.w                @extern → C++ 自研引擎 ABI（db_open / db_exec / db_query / ...）
├── ui.w                空实现占位（跨平台 GUI 后续重构）
├── wos.w               WOS 用户态（编译器内建识别 wos_sys，宿主模式自动 stub）
└── serial.w            WOS 内核态（inb/outb 内建，宿主模式自动 stub）
```

### `_runtime_shim.c` 三平台条件编译

| shim 函数 | Linux | Win32 | WOS |
|-----------|-------|-------|-----|
| `w_plat_puts` | `write(1,s,len)` | `WriteFile(stdout, ...)` | `int 0x80 rax=1 PRINT` |
| `w_plat_fopen` | `fopen(p,m)` | `CreateFileA(...)` | `return 0`（不支持） |
| `w_plat_socket` | `socket()` | `socket()` + `WSAStartup` stub | `return -1`（不支持） |
| `w_plat_getpid` | `getpid()` | `GetCurrentProcessId()` | `return 0` |
| `w_plat_now_ms` | `clock_gettime()` | `GetTickCount64()` | 内建计数 |
| `w_plat_log` | `write(2, ...)` | `OutputDebugStringA()` | `int 0x80` |

编译器自动根据目标平台在编译 shim 时预定义对应宏：
- 默认宿主 → `(自动)`
- `-native` → `-DWLANG_NATIVE`

---

## 十四、Runtime 库（自动链接）

编译器自动把以下 3 个模块和用户代码一起编译：

| 模块 | 文件 | 启用条件 |
|------|------|---------|
| **GC + 内存安全** | `runtime/gc_runtime.c` | `-safe` 或隐式 gc 语法 |
| **异常** | `runtime/except_runtime.c` | 默认宿主开启 |
| **并发** | `runtime/coro_runtime.c` | `-thread` |
| **跨平台 shim** | `stdlib/_runtime_shim.c` | 永远注入 |

链接顺序：`_runtime_shim.c` → `gc_runtime.c` → `except_runtime.c` → `coro_runtime.c` → 用户代码。

---

## 十五、设计要点

| 维度 | 选择 |
|------|------|
| **源码分层** | C++ bootstrap (`src/`) + W 自举 (`src_w/`)，两者目录镜像 |
| **前后端分离** | 前端 AST/LocalInfo 平台无关，后端独立扩展新目标 |
| **三个后端** | x86_64-win PE（`backend/x86_64/`）· arm64-linux ELF64（`backend/arm64_linux/`）· C 交叉编译（`backend/c/`）|
| **自举** | C++ bootstrap 编译 `src_w/` → W 编译器 → 自举闭环 |
| **内存安全** | 保守式 GC + 边界/空指针检查 + unsafe 块例外 |
| **异常** | setjmp/longjmp 链（宿主）+ trap（裸机）|
| **并发** | 单线程 ucontext M:N 调度器，无抢占 |
| **平台** | 零子目录，统一 .w 文件 + C shim 条件编译 |
| **错误处理** | 异常（新代码）或返回值 `-1`（兼容裸机）|
| **GC roots** | 扫栈 + pin 注册 + 全局额外 roots |
| **裸机模型** | 无 libc、无 CRT、flat 映像、固定链接基址 |
| **新平台** | 加后端目录 + 实现 `generateNative` 接口，前端零改动 |

**命令行**：
```
wlang app.w -target x86_64-win   # 默认，Windows PE
wlang app.w -target arm64-linux  # ARM64 ELF64 交叉编译
wlang app.w -target c            # 生成 C 文本
wlang app.w -emit-c              # 旧选项兼容
```

---

## 十六、目录结构

### C++ Bootstrap 编译器（当前能跑）

```
kernel/compiler/src/
├── frontend/                前端·平台无关
│   ├── ast.h / ast.cpp      AST 定义 + LocalInfo 共享结构
│   ├── lexer.h / lexer.cpp  词法分析
│   └── parser.h / parser.cpp 语法分析
├── backend/
│   ├── x86_64/              后端 1：x86-64 Windows PE
│   │   ├── codegen.h / .cpp       x86-64 指令选择
│   │   └── machine_code.h / .cpp  机器码编码 + PE 格式
│   ├── arm64_linux/         后端 2：ARM64 Linux ELF64
│   │   ├── codegen.h / .cpp       AArch64 指令选择
│   │   └── emitter.h / .cpp       AArch64 机器码 + ELF64 文件写入
│   └── c/                   后端 3：C 交叉编译
│       └── codegen.h / .cpp       genC 函数
├── main.cpp                 三后端统一入口（-target 分发）
└── CMakeLists.txt
```

### W 语言自举编译器（用 W 写的 W 编译器）

```
kernel/compiler/src_w/
├── frontend/
│   └── parser.w             自举解析器（lexer + parser + codegen 合成一体）
├── backend/
│   ├── x86_64/              （预留，对应 C++ 后端结构）
│   ├── arm64_linux/         （预留）
│   └── c/                   （预留）
└── main.w                   （预留）
```

### 共用目录

```
kernel/compiler/
├── runtime/
│   ├── gc_runtime.h / .c     GC + 内存安全
│   ├── except_runtime.h / .c 异常
│   └── coro_runtime.h / .c   goroutine + channel + mutex + wg + atomic
├── stdlib/                   统一平铺层（16 个 .w + 1 个 C shim）
│   ├── _runtime_shim.c
│   ├── str.w / math.w / hash.w / json.w / mem.w / bit.w
│   ├── io.w / fs.w / net.w / os.w / time.w / log.w
│   ├── db.w / ui.w / wos.w / serial.w
│   └── ...
└── test_wlang/               W 语言测试用例
```

---

## 十七、编译器改造清单（后续）

C++ 种子编译器 `genC()` 需要同步：

1. **自动注入** `_runtime_shim.c` + 目标平台宏
2. **自动注入** gc/except/coro runtime 源文件（根据编译参数）
3. **新语法识别**：`gc new` / `gc collect` / `gc pin/unpin` / `stack new`
4. **新语法识别**：`throw` / `try` / `catch` / `finally` + 异常码 `Error.*`
5. **新语法识别**：`go fn()` / `chan<T>(n)` / `ch <- v` / `v = <-ch` / `select` / `mutex` / `wg`
6. **安全模式**：`-safe` 时数组下标自动插 bounds check，指针解引用自动插 null check
7. **unsafe 块**：`unsafe { ... }` 关闭安全检查
8. **import 路径**：去掉 linux/win32/native 子目录分派
9. **编译器内建 stub**：`wos_sys` / `inb` / `outb` 在宿主模式生成空函数体
10. **自举源码同步**：`selfhost/parser.w` 全部迁移到新语法（这一步最后做）