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
│   └── branch.w     # 分支管理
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
| `wit init` | 初始化仓库 | 框架 |
| `wit add <file>` | 暂存文件 | 框架 |
| `wit commit -m "msg"` | 提交 | 框架 |
| `wit log` | 历史 | 框架 |
| `wit diff` | 差异 | 待实现 |
| `wit checkout <ref>` | 切换 | 框架 |
| `wit branch [name]` | 分支 | 框架 |
| `wit status` | 状态 | 框架 |

## 未完成

- [ ] SHA1 哈希实现
- [ ] zlib 压缩/解压
- [ ] 工作区文件读写
- [ ] tree 对象构建（从 index）
- [ ] 三方合并（merge）
- [ ] rebase
- [ ] 远程仓库 (clone/push/pull)
- [ ] .witignore 忽略规则
- [ ] 交互式 add (hunk staging)
- [ ] stash