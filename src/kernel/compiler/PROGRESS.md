# W 语言编译器开发进度

> 最后更新：2026-12-23

## 项目概述

W 是一门系统级编程语言，目标比肩 C/Go 的表达能力，具备原生代码生成能力。

当前编译器：**单遍 AST → 机器码**（无 IR），x86_64 Windows PE 原生 + ARM64 Linux ELF 交叉编译。

---

## 已完成功能

### 前端 (Lexer / Parser / Typecheck)
- [x] 词法分析：标识符、数字、浮点、字符串、注释
- [x] 语法分析：表达式优先级爬升
- [x] 变量声明（C 风格类型前置）
- [x] 控制流：if/else, while, for, break, continue
- [x] 函数定义、 extern 声明、 export
- [x] 结构体、泛型函数单态化
- [x] 异常处理：try/catch/finally/throw 解析
- [x] unsafe 块解析
- [x] chan 收发解析（`ch <- val`, `<-ch`）
- [x] goroutine 启动解析（`go fn(args)`）
- [x] select 语句解析（`case ch<-v:`, `case <-ch:`, `default:`）
- [x] GC 语句（`gc collect/pin/unpin`）
- [x] mutex / waitgroup 方法调用
- [x] 类型检查：基本类型、结构体、泛型实例化

### 优化 Pass Pipeline
```
lexer → parser → typecheck → monomorphize → typecheck2
  → foldConstants       常量折叠
  → inlineFunctions     函数内联（trivial 函数展开）
  → eliminateCSE        公共子表达式消除
  → loopInvariantCodeMotion  循环不变量外提
  → eliminateDeadCode   死代码消除
  → eliminateDeadStores 死存储消除（保守式）
  → staticAnalysis      未使用变量警告
  → codegen
```

### 后端 x86_64 Windows PE
- [x] PE 文件格式生成（header, sections, imports, relocations）
- [x] Win64 调用约定（RCX/RDX/R8/R9 传参）
- [x] 寄存器作用域回收（R12-R15 callee-saved）
- [x] 栈帧管理、局部变量分配
- [x] SSE/SSE2 浮点运算（F32/F64 加减乘除、比较）
- [x] 标记清除 GC（保守式，free list 复用）
- [x] 真实 goroutine 线程（CreateThread）
- [x] channel 阻塞收发（Win32 Event 同步）
- [x] select 非阻塞轮询（chan_send_try / chan_recv_try）
- [x] mutex / waitgroup 运行时
- [x] 异常栈展开（setjmp/longjmp，Win64 修正）
- [x] 尾调用优化（`return call(args)` → jmp）
- [x] 指针解引用（`*ptr`）
- [x] kernel32.dll / msvcrt.dll 动态导入

### 后端 ARM64 Linux ELF
- [x] ELF 文件格式生成
- [x] AArch64 指令编码框架
- [x] 交叉编译验证（6/6 测试文件成功生成）

### 后端 C（实验性）
- [x] AST → C 代码生成
- [x] 泛型名净化（`@` → `_`）

---

## 未完成 / 待改进

### 架构性缺口（需长期工程）
| 项目 | 难度 | 预估工期 | 说明 |
|------|------|---------|------|
| **SSA IR 层** | 极高 | 6-12 月 | 当前单遍 AST→机器码，无法做高级优化 |
| **精确 GC** | 高 | 3-6 月 | 需 type-map，当前为保守式栈扫描 |
| **自动向量化** | 高 | 6+ 月 | 需循环分析 + SIMD 模板 |
| **DWARF/PDB 调试信息** | 中 | 1-2 月 | 当前仅有行号注释 |
| **ASan/TSan** | 高 | 2-3 月 | 内存/线程错误检测 |

### 功能缺口
| 项目 | 难度 | 说明 |
|------|------|------|
| select 公平调度 | 中 | 当前为轮询顺序，无随机化 |
| chan 缓冲容量 | 低 | 当前固定大小，可参数化 |
| 泛型结构体 | 中 | 当前仅泛型函数 |
| 接口/trait | 高 | 无多态支持 |
| 包系统 | 中 | 当前单文件编译 |
| 链接时优化 (LTO) | 高 | 需 IR 层 |

### 已知限制
- 无模块系统，所有代码单文件编译
- 无标准库实现（stdlib/ 下为声明，未接入 codegen）
- ARM64 后端仅框架级，未经实际运行验证
- C 后端为实验性，可能不支持最新语法

---

## 项目结构

```
compiler/
├── src/
│   ├── frontend/          # 词法、语法、类型检查
│   │   ├── lexer.{h,cpp}
│   │   ├── parser.{h,cpp}
│   │   ├── ast.{h,cpp}
│   │   └── typecheck.{h,cpp}
│   ├── passes/            # 优化 pass
│   │   ├── fold.{h,cpp}          # 常量折叠
│   │   ├── monomorph.{h,cpp}     # 泛型单态化
│   │   ├── cse.{h,cpp}           # 公共子表达式
│   │   ├── deadcode.{h,cpp}      # 死代码消除
│   │   ├── deadstore.{h,cpp}     # 死存储消除
│   │   ├── inline.{h,cpp}        # 函数内联
│   │   ├── licm.{h,cpp}         # 循环不变量外提
│   │   └── static_analysis.{h,cpp}  # 静态分析
│   ├── backend/
│   │   ├── x86_64/        # Windows PE 原生后端
│   │   │   ├── codegen.{h,cpp}
│   │   │   └── machine_code.{h,cpp}
│   │   ├── arm64_linux/   # Linux ELF 交叉编译后端
│   │   └── c/             # C 代码生成（实验）
│   ├── main.cpp           # 编译器入口
│   └── CMakeLists.txt
├── stdlib/                # 标准库声明（未接入 codegen）
├── test_wlang/            # 测试用例（6 个核心测试）
│   └── run_tests.ps1      # 测试运行脚本
├── README.md              # 项目说明
└── PROGRESS.md            # 本文档
```

### 已清理的无用文件
- `runtime/` — C 运行时（C 后端内联输出，不依赖外部文件）
- `src_w/` — 自举实验（未接入构建）
- `src/generic.s`、`src/test_generic.exe` — 遗留产物
- `test_wlang/` 中未验证的测试（stdlib_all, m3_test, json_test, hash_test, db_all, asm, bitops_c, gmin, kernel, obj）

---

## 测试状态

| 测试 | x86_64 Windows | ARM64 Linux |
|------|---------------|-------------|
| feature (GC/异常) | ✅ pass | ✅ 编译成功 |
| bitops (位运算) | ✅ pass | ✅ 编译成功 |
| global (全局变量) | ✅ pass | ✅ 编译成功 |
| io (输入输出) | ✅ pass | ✅ 编译成功 |
| shift (移位) | ✅ pass | ✅ 编译成功 |
| generic (泛型) | ✅ pass | ✅ 编译成功 |

---

## 与 GCC/MSVC 的差距评估

```
当前完成度：~25%（相对于 GCC 4.0 能力）

已具备：
  - 基础前端（lexer/parser/typecheck）
  - 中级优化（常量折叠/CSE/内联/LICM/死代码）
  - 原生代码生成（PE/ELF）
  - 并发原语（goroutine/chan/select/mutex）
  - 异常处理
  - 标记清除 GC

核心差距：
  - 无 IR 层 → 无法做跨过程分析、寄存器分配优化
  - 无调试信息 → 无法断点调试
  - 无标准库 → 只有裸系统调用
  - 无包/模块系统 → 无法工程化
  - 无精确 GC → 保守式，可能误标
```