// wit/src/repo.w -- 仓库结构
//
// wit 仓库布局（对标 .git/，但更扁平）：
//
//   .wit/
//   ├── HEAD              当前分支引用
//   ├── objects/          内容寻址对象库
//   │   ├── <2-char>/     SHA1 前两位作目录
//   │   │   └── <38-char> 对象文件（zlib 压缩）
//   ├── refs/
//   │   ├── heads/        分支指针
//   │   └── tags/         标签
//   ├── index             暂存区（二进制）
//   └── config            仓库配置

import std.io;
import std.os;

w64 WIT_DIR = 0;        // ".wit"

// 检查是否在 wit 仓库内
w64 repo_locate() {
    // 从当前目录向上查找 .wit/
    // TODO: 遍历父目录
    return 0; // 找到返回 1，未找到返回 0
}

// 读取 HEAD 文件
w64 repo_read_head(wstring out) {
    // HEAD 内容格式："refs/heads/master"
    // TODO: 读取 .wit/HEAD
    return 0;
}

// 解析 ref 到 SHA1
w64 repo_resolve_ref(wstring ref, wstring sha_out) {
    // TODO: 读取 .wit/refs/<ref>
    return 0;
}

// 初始化新仓库
w64 cmd_init() {
    // 创建 .wit/ 目录结构
    // TODO: mkdir(".wit")
    // TODO: mkdir(".wit/objects")
    // TODO: mkdir(".wit/objects/xx")  (按需)
    // TODO: mkdir(".wit/refs")
    // TODO: mkdir(".wit/refs/heads")
    // TODO: mkdir(".wit/refs/tags")

    // 写 HEAD，默认指向 master
    // TODO: write_file(".wit/HEAD", "ref: refs/heads/master\n")

    // 写空 index
    // TODO: write_file(".wit/index", "")

    println("Initialized empty wit repository in .wit/");
    return 0;
}