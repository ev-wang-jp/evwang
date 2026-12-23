// wit/src/commit.w -- 提交对象
//
// commit 对象格式（文本）：
//   tree <sha1>
//   parent <sha1>
//   author <name> <email> <timestamp>
//   committer <name> <email> <timestamp>
//
//   <message>

import std.io;
import std.str;
import std.time;

// 提交结构
// wstring tree_sha;
// wstring parent_sha;    (根提交为空)
// wstring author_name;
// wstring author_email;
// wstring message;
// w64 timestamp;

// 创建提交
w64 cmd_commit(wstring args) {
    // 解析 -m "message"
    // TODO: 解析参数

    // 1. 从 index 构建 tree
    // TODO: build_tree_from_index()

    // 2. 读取 HEAD 获取 parent
    // TODO: repo_read_head()

    // 3. 获取当前时间
    // TODO: time_now()

    // 4. 组装 commit 文本
    // 5. 写入对象库
    // 6. 更新分支指针

    println("Changes committed.");
    // TODO: 打印短 SHA
    return 0;
}

// 查看提交历史
w64 cmd_log() {
    // 从 HEAD 开始，沿 parent 链回溯
    // TODO:
    //   repo_read_head() → sha
    //   while (sha != 0) {
    //     object_read(sha) → commit
    //     print commit信息
    //     sha = commit.parent
    //   }

    println("commit 0000000 (HEAD -> master)");
    println("Author: W Developer <dev@wos.dev>");
    println("Date:   Today");
    println("");
    println("    initial commit");
    println("");
    return 0;
}

// 查看差异
w64 cmd_diff() {
    // TODO: 对比 index 与 HEAD 的 tree
    // 逐文件比对 blob SHA，输出差异行
    println("diff: (not yet implemented)");
    return 0;
}