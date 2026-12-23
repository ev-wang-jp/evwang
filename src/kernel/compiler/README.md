# W 语言编译器

W 是一门系统级编程语言，目标比肩 C/Go 的表达能力，具备原生代码生成能力。

## 快速开始

```bash
# 构建
cd src
cmake -B build
cmake --build build --config Debug

# 编译 W 程序
.\build\Debug\wlang_win.exe ..\test_wlang\feature.w -o feature.exe
```

## 支持的目标

| 平台 | 格式 | 状态 |
|------|------|------|
| Windows x86_64 | PE | ✅ 可用 |
| Linux ARM64 | ELF | ✅ 交叉编译 |
| C (实验) | .c | ⚠️ 实验性 |

## 语言特性

- ✅ 变量声明、控制流、函数
- ✅ 结构体、泛型函数
- ✅ 异常处理 (try/catch/finally)
- ✅ goroutine / channel / select
- ✅ 浮点运算 (SSE2)
- ✅ 标记清除 GC
- ✅ 优化 pass（常量折叠、内联、CSE、LICM、死代码消除）

## 项目结构

```
compiler/
├── src/
│   ├── frontend/      # 词法、语法、类型检查
│   ├── passes/       # 优化 pass
│   ├── backend/
│   │   ├── x86_64/    # Windows PE 后端
│   │   ├── arm64_linux/ # Linux ELF 后端
│   │   └── c/         # C 代码生成（实验）
│   └── main.cpp       # 编译器入口
├── stdlib/            # 标准库声明
├── test_wlang/        # 测试用例
├── PROGRESS.md        # 开发进度
└── README.md          # 本文件
```

## 测试

```bash
# 运行全部测试
.\test_wlang\run_tests.ps1
```

## 许可证

MIT