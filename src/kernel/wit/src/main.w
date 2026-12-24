// wit/src/main.w -- Wit 版本控制入口
//
// wit = "wit is git" 的递归缩写
// 设计参考 git，但更简洁、更现代。
//
// 用法：
//   wit init              初始化仓库
//   wit add <file>        暂存文件
//   wit commit -m "msg"   提交
//   wit log               查看历史
//   wit diff              查看差异
//   wit checkout <ref>    切换
//   wit branch [name]     分支管理
//   wit status            查看状态

import repo;
import object;
import index;
import commit;
import branch;
import gitproto;

w64 str_eq(wstring a, wstring b) {
    w64 i = 0;
    while (a[i] != 0 && b[i] != 0) {
        if (a[i] != b[i]) { return 0; }
        i = i + 1;
    }
    return (a[i] == 0 && b[i] == 0) ? 1 : 0;
}

// commit 需要多吃一个参数：argv[2]="-m"，argv[3]=消息
w64 cmd_commit(w32 argc, wstring argv) {
    wstring msg = 0;
    if (argc >= 4 && str_eq(argv[2], "-m") == 1) {
        msg = argv[3];
    }
    return cm_commit(msg);
}

w64 cmd_help() {
    println("wit -- a better version control system");
    println("");
    println("Usage: wit <command> [arguments]");
    println("");
    println("Commands:");
    println("  init              Create an empty wit repository");
    println("  add <file>        Add file contents to the index");
    println("  rm <file>         Remove file from index and disk");
    println("  commit -m <msg>   Record changes to the repository");
    println("  log               Show commit history");
    println("  diff              Show staged changes vs HEAD");
    println("  checkout <ref>    Switch branches");
    println("  branch [name]     List or create branches");
    println("  status            Show working tree status");
    println("  reset             Unstage all changes");
    println("  restore           Restore working tree from HEAD");
  println("  clone <url>        Fetch objects from a remote repo");
    println("  help              Show this help");
    return 0;
}

w32 main(w32 argc, wstring argv) {
    if (argc < 2) {
        cmd_help();
        return 0;
    }

    wstring cmd = argv[1];

    if (str_eq(cmd, "init") == 1) { return cmd_init(); }
    if (str_eq(cmd, "add") == 1) { return cmd_add(argv[2]); }
    if (str_eq(cmd, "rm") == 1) { return cmd_rm(argv[2]); }
    if (str_eq(cmd, "commit") == 1) { return cmd_commit(argc, argv); }
    if (str_eq(cmd, "log") == 1) { return cmd_log(); }
    if (str_eq(cmd, "diff") == 1) { return cmd_diff(); }
    if (str_eq(cmd, "checkout") == 1) { return cmd_checkout(argv[2]); }
    if (str_eq(cmd, "branch") == 1) { return cmd_branch(argv[2]); }
    if (str_eq(cmd, "status") == 1) { return cmd_status(); }
    if (str_eq(cmd, "reset") == 1) { return cmd_reset(); }
    if (str_eq(cmd, "restore") == 1) { return cmd_restore(); }
    if (str_eq(cmd, "clone") == 1) { return cmd_clone(argc, argv); }
    if (str_eq(cmd, "help") == 1) { return cmd_help(); }

    println("wit: unknown command: ");
    println(cmd);
    println("");
    cmd_help();
    return 1;
}
