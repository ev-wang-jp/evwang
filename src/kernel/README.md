# WOS Kernel 项目集

W 语言生态系统的核心组件集合。

## 项目列表

| 项目 | 说明 | 状态 |
|------|------|------|
| [compiler/](compiler/) | W 语言编译器（x86_64 PE / ARM64 ELF） | ~25% 完成 |
| [os/](os/) | WOS 操作系统内核 | 开发中 |
| [wdb/](wdb/) | W 语言调试器（CDB 实现） | 骨架 |
| [wit/](wit/) | 版本控制系统（git 改进版） | 骨架 |

## 快速开始

### 构建编译器

```bash
cd compiler/src
cmake -B build
cmake --build build --config Debug
```

### 构建 wdb

```bash
cd wdb
.\build.ps1
```

### 构建 wit

```bash
cd wit
.\build.ps1
```

## 语言特性

- 系统级语言，C 风格类型前置声明
- 原生代码生成（无虚拟机）
- 内置并发原语（goroutine / channel / select）
- 标记清除 GC（保守式）
- 异常处理（try/catch/finally）

## 许可证

MIT