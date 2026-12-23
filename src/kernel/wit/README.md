# wit -- a better version control system

"wit is git" 的递归缩写。设计参考 git，但更简洁、更现代。

## 快速开始

```bash
# 构建（需要 wlang 编译器）
.\build.ps1

# 初始化仓库
wit init

# 暂存与提交
wit add src/main.w
wit commit -m "initial commit"

# 查看历史
wit log
```

## 命令

| 命令 | 功能 |
|------|------|
| `wit init` | 初始化仓库 |
| `wit add <file>` | 暂存文件 |
| `wit commit -m "msg"` | 提交 |
| `wit log` | 查看历史 |
| `wit diff` | 查看差异 |
| `wit checkout <ref>` | 切换分支 |
| `wit branch [name]` | 分支管理 |
| `wit status` | 工作区状态 |

## 与 git 的兼容性

- 对象格式兼容：blob/tree/commit 使用相同的 SHA1 哈希
- 未来可互通：wit 仓库理论上可被 git 读取

## 项目结构

```
wit/
├── src/
│   ├── main.w       # 命令分派
│   ├── repo.w       # 仓库结构
│   ├── object.w     # 内容寻址对象库
│   ├── index.w      # 暂存区
│   ├── commit.w     # 提交对象
│   └── branch.w     # 分支管理
├── build.ps1        # 构建脚本
├── README.md        # 本文件
└── PROGRESS.md      # 开发进度
```

## 依赖

- [wlang 编译器](../compiler/) — 用于编译 W 源码

## 许可证

MIT