// wsql/src/main.w -- wsql SQL 引擎入口
//
// wsql = 用 W 语言实现的 SQL 引擎，对标 MySQL。
// 模块: lexer -> parser -> storage -> executor

import std.io;
import lexer;
import parser;
import storage;
import executor;

w64 str_eq(wstring a, wstring b) {
    w64 i = 0;
    while (a[i] != 0 && b[i] != 0) {
        if (a[i] != b[i]) { return 0; }
        i = i + 1;
    }
    if (a[i] == 0 && b[i] == 0) { return 1; }
    return 0;
}

w64 help() {
    w_plat_puts("wsql -- a W-implemented SQL engine");
    w_plat_puts("");
    w_plat_puts("Usage:");
    w_plat_puts("  wsql            enter interactive REPL");
    w_plat_puts("  wsql help       show this help");
    w_plat_puts("");
    w_plat_puts("Supported SQL:");
    w_plat_puts("  CREATE TABLE t (id INT, name TEXT);");
    w_plat_puts("  INSERT INTO t VALUES (1, 'alice');");
    w_plat_puts("  SELECT * FROM t;");
    w_plat_puts("  SELECT * FROM t WHERE id = 1;");
    w_plat_puts("  DROP TABLE t;");
    w_plat_puts("  SHOW TABLES;");
    return 0;
}

@export w32 main() {
    w_plat_puts("wsql 0.2 -- a W-implemented SQL engine");
    w_plat_puts("");
    w_plat_puts("Type 'help' for commands, 'exit' to quit.");
    w_plat_puts("");

    w8 line[4096];
    w64 running = 1;
    while (running == 1) {
        w_plat_puts("wsql> ");
        w32 n = w_plat_readline((wstring)line, 4096);
        if (n <= 0) {
            running = 0;
        } else {
            // 检查元命令
            if (str_eq((wstring)line, "exit") == 1 || str_eq((wstring)line, "quit") == 1) {
                running = 0;
            } else if (str_eq((wstring)line, "help") == 1) {
                help();
            } else {
                // 解析并执行 SQL
                w64 ok = parse(line);
                if (ok == 1) {
                    executor_run();
                } else {
                    w_plat_puts("Error: could not parse SQL statement.");
                }
            }
        }
    }

    w_plat_puts("bye.");
    return 0;
}