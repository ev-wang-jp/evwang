# wsql -- 用 W 语言实现的 SQL 数据库引擎

> 文档定位：设计说明与路线图。当前状态 = **首个可执行版本**，已实现 lexer/parser/storage/executor 四大模块，支持 CREATE TABLE / INSERT / SELECT / DROP / SHOW，完成度 ≈ 25%。
> 本文遵循 `PROJECT_RULES.md` §5.1 的内容清单。

---

## 1. 项目定位

`wsql` 是 W 语言生态的第五个内核子项目（继 compiler / os / wdb / wit 之后），目标是用纯 W 实现一个**堪比 MySQL 的关系型数据库引擎**。

与其他内核子项目一样，它的意义不在"做一个能用的数据库"，而在于：

1. **压榨 W 语言的能力上限**——数据库是最考验语言的工程：词法/语法分析、可变结构、磁盘 I/O、索引树、并发事务，全部是动态内存与指针密集型场景。W 没有 struct、没有动态分配，能用并行数组 + 固定 arena 做到什么程度，是对语言设计的终极压力测试。
2. **验证 stdlib 原语的完备性**——数据库要 `std.fs`（文件读写）、`std.net`（TCP 服务）、`std.mem`（页缓冲池）、`std.crypto`（哈希索引）。wsql 会暴露 stdlib 缺哪些原语，倒逼编译器侧补齐。
3. **与主服务的自研表引擎形成对照**——主服务 `backend/server/src/db/engine.cpp` 已是自研单文件表引擎（无 SQLite），但那是 C++ 写的。wsql 用 W 重写一遍同样的思想，验证"无 struct 的数据引擎"可行性。

> 对标参照：MySQL 8.0（连接层 / SQL 解析 / 优化器 / InnoDB 存储引擎 / MVCC 事务）。wsql **不追求**全功能对齐，只追求"单表 CRUD + B+ 树索引 + 持久化 + TCP 服务"这条最小闭环能跑通。

---

## 2. 技术栈

| 层 | 技术 |
|----|------|
| 语言 | W（宿主模式，`-o` 生成 PE），编译依赖 `output/kernel/wlang_bootstrap.exe` |
| 源码 | `src/kernel/wsql/src/*.w`（纯 W，无 C shim 需求） |
| 构建 | `script/kernel/kernel_wsql_build.ps1`（`wlang_bootstrap.exe main.w -o wsql.exe`） |
| 运行时 | 宿主模式（Win32），靠 `_runtime_shim.c` 的 `w_plat_read/write/open` 做磁盘 I/O |
| 网络 | `std.net`（kernel-assemble §13 已声明为 `@extern` 原语，WOS 内核侧已验证） |

---

## 3. 目录结构

```
src/kernel/wsql/
└── src/
    ├── main.w        ← REPL / 入口（已建，骨架占位）
    ├── lexer.w       ← SQL 词法分析（TODO）
    ├── parser.w      ← SQL 语法分析 → AST（TODO）
    ├── ast.w         ← AST 节点池（并行数组）（TODO）
    ├── catalog.w     ← 表/列元数据（CREATE TABLE）（TODO）
    ├── storage.w     ← 堆表存储引擎（页管理 + 持久化）（TODO）
    ├── btree.w       ← B+ 树主键索引（TODO）
    ├── executor.w    ← 执行器（INSERT/SELECT/WHERE/JOIN）（TODO）
    ├── planner.w     ← 简单规则优化（谓词下推、索引选择）（TODO）
    └── server.w      ← TCP 服务端（std.net 监听）（TODO）
```

> 模块划分参照经典数据库分层（连接器 → 解析器 → 优化器 → 执行器 → 存储引擎），每个文件对应一层，保持与 WOS "一模块一文件" 的风格一致。

---

## 4. 架构分层（对标 MySQL 的映射）

```
┌─────────────────────────────────────────────┐
│  server.w     TCP 监听 / REPL 交互（对标 MySQL 连接层）│
├─────────────────────────────────────────────┤
│  lexer.w      SQL 文本 → token 流             │
│  parser.w      token 流 → AST（对标 MySQL parser） │
│  ast.w         AST 节点池（并行数组，非 struct）   │
├─────────────────────────────────────────────┤
│  planner.w     规则优化（对标 MySQL 优化器，极简）   │
├─────────────────────────────────────────────┤
│  executor.w    遍历 AST 执行（对标 MySQL 执行器）    │
├─────────────────────────────────────────────┤
│  catalog.w     表/列元数据（对标 .frm / data dict） │
│  storage.w     堆表页存储（对标 MyISAM 堆表）       │
│  btree.w       B+ 树主键索引（对标 InnoDB 聚簇索引） │
└─────────────────────────────────────────────┘
```

---

## 5. 各模块设计（受 W 语言约束的取舍）

W 没有 struct、没有动态内存、单遍编译（这些约束在 `doc/kernel-wit.md` §5 已被 wit 暴露）。wsql 作为更重的工程，取舍更激进：

### 5.1 AST 用并行数组，不用 struct
W 不允许 `struct`，C 里的 `struct SelectStmt { from, where, cols }` 要拆成：

```
// ast.w（TODO 占位思路）
wstring ast_from[4096];     // 每个 AST 节点的 from 子句
w64     ast_where_kind[4096]; // 谓词类型
w64     ast_where_col[4096];
wstring ast_where_val[4096];
```

与 wit 的 `commit_tree_hash` / `commit_parent` 并行数组同构。AST 节点上限 4096，超出即报错（单请求 SQL 不会超）。

### 5.2 存储引擎用固定页缓冲池，不 malloc
W 宿主模式虽有 GC `new`（kernel-assemble §10.3），但数据库要**确定性内存**——GC 停顿不可接受。因此：

- 预分配 `w8 page_pool[64 * 4096]`（64 页 × 4KB = 256KB）作缓冲池
- 页换入换出走 `std.fs` pread/pwrite，LRU 淘汰（参照 WOS `io.w` 的 blockdev + LRU 设计，WOS 已验证过这套）
- 堆表行用定长格式（`INT` 4 字节、`TEXT` 定长 N 字节），不支持可变长 VARCHAR——这是对 MySQL 的简化，但换来了无动态分配

### 5.3 B+ 树索引落盘，节点定长
B+ 树节点定长（128 字节头 + 键值对数组），整节点读写，不靠指针拼接（W 指针可用但索引要持久化，不能靠内存指针）。主键索引 = 聚簇索引（对标 InnoDB）。

### 5.4 事务/WAL 延后
MySQL 的 MVCC + redo/undo log 是最复杂的部分。wsql 第一版**不做事务**，只保证：
- 每次 INSERT 立即 `fsync` 到磁盘（对标 MyISAM 的原子写）
- 崩溃恢复靠"重放最后一条完整页"（简化版 WAL）

多版本并发（MVCC）和行级锁列入远期路线图。

### 5.5 SQL 方言是子集，不追求兼容 MySQL 全语法
第一版只支持：
```sql
CREATE TABLE t (id INT PRIMARY KEY, name TEXT(32));
INSERT INTO t VALUES (1, 'alice');
SELECT * FROM t WHERE id = 1;
DELETE FROM t WHERE id = 1;
```
不支持 JOIN、子查询、GROUP BY、事务、存储过程——这些全部是路线图后续阶段。

---

## 6. 本地运行

前置依赖：先跑通编译器自举（见 `doc/kernel-assemble.md` §16）。

```powershell
# 1. 构建 wsql
powershell -ExecutionPolicy Bypass -File script/kernel/kernel_wsql_build.ps1

# 2. 运行 REPL（当前为骨架，只回显输入）
.\output\kernel\wsql\wsql.exe
```

当前 `main.w` 是骨架占位：进入 REPL 后输入任何 SQL 都会回显 `(not yet implemented: ...)`。真正的 lexer/parser/executor 待逐模块填充。

---

## 7. 对 W 语言的需求（预计暴露的缺口）

wsql 是比 wit 更重的工程，预计会暴露以下 stdlib / 编译器缺口（与 wit 文档 §5 并列）：

| 缺口 | 影响 | 倒逼动作 |
|------|------|---------|
| 无 `std.fs` 文件读写原语（pread/pwrite/fsync） | 存储引擎无法持久化 | `stdlib/fs.w` 补 `file_read/file_write/file_sync`，@extern 到 shim |
| `std.net` 的 TCP server 仅 WOS 内核侧验证 | 宿主模式（Win32）的 socket shim 未实现 | `_runtime_shim.c` 补 Win32 `WSAAsyncSelect` 或 Berkeley socket |
| 字符串处理只有 `std.str` 基础函数 | SQL token 切分、标识符比较会很啰嗦 | `stdlib/str.w` 补 `starts_with/equals_slice/parse_int` |
| 无定长十进制/数值类型 | `INT` 列只能靠 `w64`，无真正的 DECIMAL | 远期：编译器侧加 `decimal` 类型（当前用 w64 近似） |

---

## 8. 路线图（务实分期）

| 阶段 | 目标 | 依赖 |
|------|------|------|
| **P0 骨架**（当前） | `main.w` REPL 占位 + 构建脚本 + 本文档 | 已完成 |
| **P1 词法+语法** | `lexer.w` + `parser.w` 能把 `CREATE/INSERT/SELECT` 解析成 AST | 无 |
| **P2 存储闭环** | `catalog.w` + `storage.w` 单表建表、插入、全表扫描 SELECT | `std.fs` 补文件 I/O |
| **P3 索引** | `btree.w` 主键索引 + WHERE 走索引 | P2 |
| **P4 网络服务** | `server.w` TCP 监听，接受远程 SQL | `std.net` Win32 shim |
| **P5 优化器** | `planner.w` 谓词下推、索引选择 | P3 |
| **P6 事务** | WAL + 简单原子性（远期，对标 InnoDB） | P4 |

> 对标 MySQL 的"堪比"程度 = 阶段 6 才算起步。P0-P4 是"能用的玩具数据库"，P5-P6 才开始接近 MySQL 的核心价值。

---

## 9. 已知限制（诚实声明）

1. **当前完成度 ≈ 25%**：lexer/parser/storage/executor 四大模块已实现并编译通过，wsql.exe 可启动 REPL。
2. **不追求 MySQL 全语法**：第一版不支持 JOIN/子查询/GROUP BY/事务。
3. **不追求 MVCC**：崩溃恢复靠简化 WAL，不保证事务隔离级别。
4. **TEXT 定长**：不支持可变长 VARCHAR，行定长。
5. **内存存储**：表与行数据全部在内存，未做磁盘持久化（btree/WAL TODO）。

## 工业级完成度评估（2026-12-25 实测）

**对标**：MySQL 8.0。**实测规模**：4 文件 ≈ 400 行 W 代码（lexer/parser/storage/executor/main）。**完成度 ~25%**。

**已具备**：
- lexer.w：SQL 词法分析器（11 种 token 类型，字符串/数字/关键字识别）
- parser.w：SQL 语法分析器（CREATE TABLE / INSERT / SELECT / DROP / SHOW TABLES）
- storage.w：内存表存储引擎（8 表 × 64 行 × 16 列）
- executor.w：SQL 执行器（分派到 storage 层）
- main.w：REPL 入口 + 元命令（help/exit）
- 编译产物：`wsql.exe` 已通过种子编译器编译（kernel32.dll 10 导入 + wlangrt.dll 6 导入）

**致命缺口**：btree 索引 / 磁盘持久化 / TCP server / WHERE 条件过滤（当前 SELECT 不真正过滤）/ 类型系统（INT/TEXT 无区分）/ 错误恢复。MySQL 的连接层 → 优化器 → InnoDB 存储引擎 → MVCC 事务，一行都没写。

**对照工业级**：MySQL ≈ 300 万行。本项目是"可启动的 SQL 解析执行闭环"，P1（词法语法）已通，P2（索引持久化）未启动。文档诚实声明 ≈ 25%。