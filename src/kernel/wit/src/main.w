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

import std.io;
import std.str;
import std.os;

// ---- 前向声明 ----
w64 cmd_init();
w64 cmd_add(wstring args);
w64 cmd_commit(wstring args);
w64 cmd_log();
w64 cmd_diff();
w64 cmd_checkout(wstring args);
w64 cmd_branch(wstring args);
w64 cmd_status();
w64 cmd_help();

w64 str_eq(wstring a, wstring b) {
    w64 i = 0;
    while (a[i] != 0 && b[i] != 0) {
        if (a[i] != b[i]) { return 0; }
        i = i + 1;
    }
    return (a[i] == 0 && b[i] == 0) ? 1 : 0;
}

// 提取第一个空格前的命令名
w64 cmd_name(wstring line, wstring out) {
    w64 i = 0;
    while (line[i] != 0 && line[i] != ' ') {
        out[i] = line[i];
        i = i + 1;
    }
    out[i] = 0;
    return i;
}

// 提取参数部分（跳过命令名和空格）
wstring cmd_args(wstring line) {
    w64 i = 0;
    while (line[i] != 0 && line[i] != ' ') { i = i + 1; }
    while (line[i] == ' ') { i = i + 1; }
    return line + i;
}

w32 main(w32 argc, wstring argv) {
    if (argc < 2) {
        cmd_help();
        return 0;
    }

    wstring cmd = argv[1];

    if (str_eq(cmd, "init") == 1) { return cmd_init(); }
    if (str_eq(cmd, "add") == 1) { return cmd_add(argv[2]); }
    if (str_eq(cmd, "commit") == 1) { return cmd_commit(argv[2]); }
    if (str_eq(cmd, "log") == 1) { return cmd_log(); }
    if (str_eq(cmd, "diff") == 1) { return cmd_diff(); }
    if (str_eq(cmd, "checkout") == 1) { return cmd_checkout(argv[2]); }
    if (str_eq(cmd, "branch") == 1) { return cmd_branch(argv[2]); }
    if (str_eq(cmd, "status") == 1) { return cmd_status(); }
    if (str_eq(cmd, "help") == 1) { return cmd_help(); }

    println("wit: unknown command: ");
    println(cmd);
    println("");
    cmd_help();
    return 1;
}

w64 cmd_help() {
    println("wit -- a better version control system");
    println("");
    println("Usage: wit <command> [arguments]");
    println("");
    println("Commands:");
    println("  init              Create an empty wit repository");
    println("  add <file>        Add file contents to the index");
    println("  commit -m <msg>   Record changes to the repository");
    println("  log               Show commit history");
    println("  diff              Show changes between commits");
    println("  checkout <ref>   Switch branches or restore files");
    println("  branch [name]     List or create branches");
    println("  status            Show working tree status");
    println("  help              Show this help");
    return 0;
}