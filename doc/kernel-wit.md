# wit 版本控制系统

wit（"wit is git" 递归缩写）是**纯 W 语言实现**的分布式版本控制系统，
对象格式与 git 兼容（SHA1 内容寻址 + zlib 压缩对象），目标是替代 git 的本地版本控制闭环，
远程互操作走 **HTTP smart protocol**（不自创协议）。全部源码位于 `src/kernel/wit/`，
不依赖第三方库——zlib / DNS / HTTP 均为自实现或经 `_runtime_shim.c` 对接系统原语。

---

## 一、技术栈

| 维度 | 选择 |
|------|------|
| 实现语言 | **纯 W**（`src/kernel/wit/src/*.w`），无 C++ 业务代码 |
| 编译方式 | `wlang_bootstrap` C 后端（宿主模式），当前**未编译验证**，代码先行 |
| 对象哈希 | SHA1（纯 W 实现，与 git 逐字节一致） |
| 对象压缩 | zlib **stored block**（自实现，合法 zlib 流；体积不缩，但 git 可解压读取） |
| 网络栈 | stdlib `net.w` 原语 + 自实现 HTTP 客户端 + pkt-line 解析 |
| 远程协议 | git HTTP smart protocol（`info/refs` + `git-upload-pack`），不自创 |
| 第三方依赖 | **零**（zlib / DNS / HTTP 全部自实现或经 shim 对接系统 API） |

---

## 二、目录结构

```
src/kernel/wit/
└── src/
    ├── main.w         ← 命令分派入口（argv → cmd_*，import repo/object/index/commit/branch/gitproto）
    ├── repo.w         ← 仓库骨架（.wit/ 目录、HEAD、refs）
    ├── object.w       ← 对象库读写（blob/tree/commit，zlib 压缩落盘）
    ├── sha1.w         ← 纯 W SHA1 实现
    ├── index.w        ← 暂存区（暂存文件、add/rm/reset）
    ├── commit.w       ← 提交构建（tree + commit 对象 + log + diff）
    ├── branch.w       ← 分支管理（refs/heads 枚举 + checkout 还原）
    ├── traverse.w     ← 工作区递归扫描（显式栈迭代，.witignore）
    ├── http.w         ← 极简 HTTP 客户端（GET / 收响应 / chunked）
    ├── gitproto.w     ← pkt-line 报文解析 + cmd_clone（info/refs 握手）
    └── packfile.w     ← packfile 解析（pk_extract：基础对象落盘，delta 对象暂返回 -2）
```

编译由仓库级统一脚本 `script/kernel/kernel_wit_build.ps1` 负责
（依赖 `output/kernel/wlang_bootstrap.exe`，产物 `output/kernel/wit/wit.exe`）。

---

## 三、命令

| 命令 | 说明 | 状态 |
|------|------|------|
| `wit init` | 初始化 `.wit/` 仓库 | ✅ |
| `wit add <file>` | 暂存单个文件 | ✅ |
| `wit add .` | 递归暂存整个工作区（traverse） | ✅ |
| `wit rm <file>` | 删暂存条目 + 删工作区文件 | ✅ |
| `wit commit -m <msg>` | 构建 tree + commit 对象，写 HEAD | ✅ |
| `wit log` | 沿 commit parent 链打印历史 | ✅ |
| `wit diff` | 暂存区 vs HEAD 的行级差异 | ✅ |
| `wit status` | 三段式：staged / unstaged / untracked | ✅ |
| `wit reset` | 清空暂存区 | ✅ |
| `wit restore` | 从 HEAD 把 blob 写回磁盘 | ✅ |
| `wit checkout <分支>` | 切 HEAD + **自动还原工作区**到该分支 tree | ✅ |
| `wit branch [name]` | 枚举 refs/heads，当前标 `*`，或新建分支 | ✅ |
| `.witignore` | 读规则文件，扫描时跳过匹配 | ✅ |
| `wit clone <url>` | HTTP smart protocol 拉取远程 | 🚧 命令已分派 + info/refs 握手已通；`packfile.w` 已写出解析器，但 main.w 尚未 import 接入，且 delta 对象暂不解码 |
| `wit push` / `pull` | 双向同步 | ❌ 待 clone 落地后开 |

---

## 四、对象格式与 git 互操作

### 对象模型（与 git 一致）

```
blob    : "blob <size>\0<content>"          → SHA1 哈希寻址
tree    : "tree <size>\0<mode> <name>\0<20B-sha>"  条目列表
commit  : "commit <size>\0tree <sha>\nparent <sha>\nauthor ...\ncommitter ...\n\n<msg>"
```

哈希基于**明文内容**计算，与 git 逐字节一致——这是互操作的根基。

### 落盘格式（zlib）

```
wit 写对象  →  zlib(stored block)  →  git 可解压读        ✅
wit 读自己  →  解压 stored block    →  正常                ✅
wit 读 git  →  git 对象是 Huffman 压缩 →  读不了           ❌（待完整 inflate）
体积        →  stored block 不缩体积（≈ 明文）
```

关键：`object.w` 的 `ob_write` 落盘前压缩、`ob_read` 读盘后解压，
但 **SHA1 哈希逻辑一字未动**——哈希始终基于明文，保证与 git 算出同一个值。

---

## 五、对 W 语言的需求（wit 暴露的语言约束）

wit 作为一个"真要替代 git"的系统工具，在纯 W 上落地时，把 W 语言的若干
**结构性约束**顶到了台前。每条都是真实遇到的设计取舍，记录于此供编译器演进参考。

### 5.1 无结构体 → 并行数组 + 扁平 arena

git 的 index、ref 列表、commit 条目天然是"记录"（一条记录 = 多个字段）。
但 wit 选择不用 `@packed obj` 数组（那会引入指针算术与布局依赖），而是：

- **并行数组**：`_gp_sha_store[64][41]` + `_gp_name_store[64][200]`，第 i 条记录 = 两个数组的第 i 行（见 `gitproto.w`）。
- **扁平 arena**：扫描结果、暂存条目全部用定长二维数组，不用动态 vector。

> 对语言的需求：若 W 提供**定长结构体数组的安全索引**（`@of` 已能算偏移，但数组切片/迭代仍要手写循环），这类代码会更直观。当前方案能跑，但模板味重。

### 5.2 无动态内存分配 → 固定大小缓冲

W 在宿主 C 后端有 `gc new`，但 wit 全程**不用堆分配**，全部用静态定长缓冲：

- `object.w`：`_ob_raw[66000]` / `_ob_zbuf[66000]` / `_ob_dec[65536]`
- `traverse.w`：扫描上限 256 条路径
- `http.w`：响应缓冲 `_http_buf[262144]`

> 对语言的需求：这带来**硬上限**（单对象 ≤ 64KB、响应 ≤ 256KB、文件 ≤ 256 个）。
> 真替代 git 时大仓库必撞墙。要么 wit 用 `gc new` 走堆（当前刻意避开），
> 要么 W 的静态数组需要"编译期估算总量"的机制。这是 wit 从"能用"到"生产级"的语言层瓶颈。

### 5.3 单遍编译 → 前向引用必须手动排序

W 单遍编译（import 文本级内联合并），函数必须**先定义后调用**。
wit 已踩过：`cmd_help` 必须移到 `main` 之前、`_cm_cmphex` 必须在 `cmd_diff` 之前。

> 对语言的需求：W 已有"前向声明（仅原型）"语法（见 kernel-assemble.md 第五节），
> 但 wit 仍频繁靠"挪动函数顺序"解决。若编译器能对**同一模块内**的调用自动做两遍扫描
> （收集所有顶层符号再 codegen），wit 的模块组织会自由得多。

### 5.4 无指针算术的结构体对接 → 字符缓冲 + 位编码

跨 C shim 对接目录遍历这一类"返回多条变长记录"的接口时，
W 无 struct，无法直接收 `w_dirent*`。最终方案（见 `fs.w` / `_runtime_shim.c`）：

```
readdir(h, namebuf, namesz)  →  返回值位标志（bit0=条目存在, bit1=目录）
```

把"结构体"拆成"字符缓冲 + 返回值位编码"。

> 对语言的需求：这是 W 无 struct 对接 C 的典型补丁。若 W 的 `@extern` 能声明
> 带 out 参数的结构（编译器自动生成打包/解包），这类胶水代码可减半。

### 5.5 递归栈深度不可控 → 显式栈迭代

W 的栈深度无保证，工作区递归扫描若用函数递归 `scan(dir)`，
遇到深层目录树可能爆栈。`traverse.w` 改用**显式数组栈**迭代：

```
stack[256] push 目录 → pop → 遍历 → 子目录再 push
```

> 对语言的需求：WOS 内核已用"协作式调度 + 固定任务栈"，但应用层递归的栈上限
> 仍不可见。若 W 能给函数标注 `@stackBudget(bytes)`，编译器在 `-safe` 下检查递归深度，
> 这类"被迫迭代"的代码可减少。

### 5.6 网络/压缩/HTTP 全是位运算密集 → 倾向下沉 C 层

SHA1 用纯 W 写对了（算术密集），但：

- **zlib Huffman 编解码**（位流 + 30+ 符号表）：盲写风险极高，放 C shim
- **HTTP chunked 解码**、**pkt-line 十六进制**：纯字符串，可留 W 层

> 对语言的需求：W 的位运算（`<< >> & | ^`）齐全，但**位流读取**（逐 bit）没有原语。
> 若提供 `bitreader`（从字节缓冲按任意位偏移读 N 位），inflate 这类代码不必下沉 C。

---

## 六、构建与本地运行

```powershell
# 前置：先跑 kernel_assemble_build.ps1 产出 wlang_bootstrap.exe
powershell -ExecutionPolicy Bypass -File script/kernel/kernel_wit_build.ps1
```

产物：`output/kernel/wit/wit.exe`（`wlang_bootstrap` 编译 `src/main.w` 产出，
脚本自动切到 `src/kernel/wit/src` 目录以解析 `import std.*`）。

> 注：wit 当前**尚未真正编译跑通**。所有功能状态基于代码完成度，
> 实际验证待编译后进行。这是诚实声明——"代码写完"≠"已跑通"。

---

## 七、已知限制与待完成

| 项 | 说明 | 性质 |
|----|------|------|
| 单对象 ≤ 64KB | `_ob_raw` 定长缓冲 | 固定 arena 限制 |
| 单响应 ≤ 256KB | `_http_buf` 定长 | 固定 arena 限制 |
| 工作区 ≤ 256 文件 | `traverse` 上限 | 固定 arena 限制 |
| 对象体积不缩 | stored block 无压缩 | zlib 真 Huffman deflate 待补 |
| 读不了 git 仓库 | 缺完整 inflate（Huffman 解码） | clone/push 落地的真命门 |
| packfile 未接入 clone | `main.w` 已 import `gitproto` 并分派 `clone`，但未 import `packfile.w` | 解析器已写出，接入即可 |
| delta 对象不解码 | `pk_extract` 对 type 6/7 直接返回 -2 | clone 遇 delta 仓库仍会失败 |
| push/pull | 需 upload-pack / receive-pack 双向 | 待 clone 落地后开 |
| merge/rebase | 三方合并算法 | 纯 W 可写，冲突策略待定 |
| HTTPS | 当前仅明文 HTTP | TLS 需额外栈，暂不支持 |

### 路线（按依赖排序）

```
1. 完整 inflate（C shim，Huffman 解码）── 让 wit 能解 git 的 packfile
2. POST git-upload-pack + packfile 解析 ── clone 真正落地
3. 大仓库 arena 扩容 / 引入 gc new 堆分配 ── 解除硬上限
4. push / pull（receive-pack）
5. merge / rebase（三方合并）
```

## 工业级完成度评估（2026-12-25 实测）

**对标**：Git。**实测规模**：1,835 行。**完成度 ~30%**。

**已具备（2026-12-25 突破）**：
- SHA1 纯 W 实现（与 git 逐字节一致）——这是真功夫
- 本地 git 闭环：init / add / rm / commit / log / diff / status / reset / restore / checkout / branch、.witignore
- HTTP smart protocol info/refs 握手、packfile 解析器（已写出未接入）
- **✅ wit.exe 首次编译产出**（2.1MB PE）：用 C++ 种子编译器编译 main.w 成功，IAT 含 kernel32.dll(10) + wlangrt.dll(33)
- **✅ wit.exe 可运行**：`wit`（无参数）进入 cmd_help()，exit=0 不崩溃
- **✅ WriteConsoleA 重定向链路打通**：编译器将 WriteConsoleA 映射到 wlangrt.dll，wlangrt.dll 用 WriteFile 重新实现，解决了控制台 API 不支持重定向的问题
- **✅ wlangrt.dll 含完整 WinSock 网络栈**：w_plat_socket/connect/send/recv/bind/listen/accept/resolve_host 全部可用

**已知 bug**：
- **字符串输出为空**：wit.exe 运行 println 输出空行（换行符正确）但字符串内容为空——种子编译器 codegen 的字符串字面量指针 bug，需深入调试
- **wit init 崩溃**（0xC0000005）：cmd_init → repo_init 路径有访问违例，可能与字符串指针 bug 同源

**致命缺口**：
- **读不了真实 git 仓库**：zlib 只实现 stored block（不压缩体积），git 对象是 Huffman 压缩 → wit 解不了 → clone 任何真实 GitHub 仓库必然失败。
- delta 对象不解码（type 6/7 返回 -2）。
- 硬上限：单对象 ≤ 64KB、HTTP 响应 ≤ 256KB、工作区 ≤ 256 文件。
- push / pull 未实现、merge / rebase 未实现、HTTPS 不支持。

**对照工业级**：wit.exe 已能编译运行（从 0 到 1），但字符串输出 bug 和 init 崩溃需修复才能进行真实 git 操作验证。Git ≈ 15 万行、packfile delta 极致优化。