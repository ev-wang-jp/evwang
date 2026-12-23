# wit -- 更好用的版本控制系统

> "wit is git" 的递归缩写。设计参考 git，但更简洁、更现代。

## 设计目标

| 维度 | git | wit (目标) |
|------|-----|-----------|
| 仓库布局 | `.git/` 深层嵌套 | `.wit/` 扁平结构 |
| 对象存储 | zlib + SHA1 | zlib + SHA1 (兼容) |
| 暂存区 | index 二进制 | index 二进制 (兼容) |
| 分支 | 任意 | 任意 |
| 用户体验 | 复杂命令集 | 简化、智能默认 |

## 与 git 的兼容性设计

- **对象格式兼容**：blob/tree/commit 对象格式与 git 相同
- **SHA1 哈希兼容**：相同内容产生相同 SHA1
- **未来可互通**：wit 仓库理论上可被 git 读取（反之亦然）

## 架构

```
wit/
├── src/
│   ├── main.w       # 命令分派
│   ├── repo.w       # 仓库结构与初始化
│   ├── object.w     # 内容寻址对象库
│   ├── index.w      # 暂存区
│   ├── commit.w     # 提交对象与历史
│   ├── branch.w     # 分支管理
│   └── sha1.w       # SHA-1 纯 W 实现
└── PROGRESS.md
```

## 核心概念

### 对象模型
所有内容通过 SHA1 哈希寻址：
- **blob** — 文件内容（不含路径）
- **tree** — 目录列表（文件名 → blob SHA）
- **commit** — 一次提交（tree + parent + author + message）

### 提交链
```
commit_A ← commit_B ← commit_C (HEAD)
              ↑           ↑
            parent      master
```

## 命令清单

| 命令 | 功能 | 状态 |
|------|------|------|
| `wit init` | 初始化仓库 | ✅ 已实现 |
| `wit add <file>` | 暂存单个文件 | ✅ 已实现 |
| `wit add .` | 递归暂存整个工作区 | ✅ 已实现 |
| `wit rm <file>` | 从暂存区删除并删工作区文件 | ✅ 已实现 |
| `wit commit -m "msg"` | 提交 | ✅ 已实现 |
| `wit log` | 历史 | ✅ 已实现 |
| `wit diff` | 暂存区 vs HEAD 差异 | ✅ 已实现 |
| `wit status` | 三段式状态（staged/unstaged/untracked） | ✅ 已实现 |
| `wit reset` | 清空暂存区 | ✅ 已实现 |
| `wit restore` | 从 HEAD 还原工作区 | ✅ 已实现 |
| `wit checkout <branch>` | 切分支并自动还原工作区 | ✅ 已实现 |
| `wit branch [name]` | 列出/创建分支 | ✅ 已实现 |
| `.witignore` | 忽略规则（子串匹配） | ✅ 已实现 |

## 未完成（按依赖排序）

- [x] SHA1 哈希实现（纯 W，FIPS 180-4）
- [x] 工作区递归遍历（traverse.w + shim 目录遍历）
- [x] checkout 工作区文件还原
- [x] 分支全量枚举（遍历 refs/heads/）
- [x] .witignore 忽略规则
- [x] zlib 格式封装（自实现 stored-block，对象落盘 = 合法 zlib 流，git 可解压读取）
- [ ] zlib 真压缩（dynamic-Huffman，体积优化；当前 stored block 不缩体积）
- [ ] 完整 inflate（读 git 默认的 Huffman 压缩对象；当前仅解压 wit 自己写的 stored block）
- [ ] 远程仓库 clone/push/pull（git 协议实现，需网络栈）
- [ ] 三方合并 merge
- [ ] rebase
- [ ] 交互式 add (hunk staging)
- [ ] stash