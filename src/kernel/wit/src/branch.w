// wit/src/branch.w -- 分支管理
//
// 分支 = .wit/refs/heads/<name> 文件，内容为该分支最新提交的 SHA1。
// HEAD 文件记录当前所在分支："ref: refs/heads/<name>"

import std.io;
import std.str;

// 列出所有分支
w64 branch_list() {
    // TODO: 遍历 .wit/refs/heads/ 目录
    // TODO: 读取 HEAD 标记当前分支

    println("* master");  // 临时
    return 0;
}

// 创建新分支
w64 branch_create(wstring name) {
    // 1. 读取当前 HEAD 的 SHA1
    // TODO: sha = repo_resolve_ref("HEAD")

    // 2. 写入 .wit/refs/heads/<name>
    // TODO: write_file(".wit/refs/heads/" + name, sha)

    print("created branch: ");
    println(name);
    return 0;
}

// 切换分支
w64 cmd_checkout(wstring args) {
    // 1. 解析目标 ref（分支名或 SHA1）
    // 2. 读取目标 commit
    // 3. 对比当前 tree 与目标 tree
    // 4. 更新工作区文件
    // 5. 更新 HEAD

    // TODO:
    //   wstring target_sha = repo_resolve_ref(args)
    //   wstring cur_sha = repo_resolve_ref("HEAD")
    //   if (target_sha == cur_sha) { println("already on this branch"); return 0; }

    //   // 安全检查：工作区是否有未提交修改
    //   // 如有变更且会被覆盖，拒绝切换

    //   // 更新工作区
    //   update_working_tree(cur_sha, target_sha)

    //   // 更新 HEAD
    //   write_file(".wit/HEAD", "ref: refs/heads/" + args)

    print("switched to branch: ");
    println(args);
    return 0;
}

w64 cmd_branch(wstring args) {
    if (args == 0 || args[0] == 0) {
        return branch_list();
    }
    return branch_create(args);
}