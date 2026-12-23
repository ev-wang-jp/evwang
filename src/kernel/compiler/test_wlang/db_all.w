import std.db;

// std/db.w 端到端验证（自研存储引擎 C ABI 桥，替换 SQLite 绑定）
w32 main() {
    if (db_open("dbdata") != 0) { puts("FAIL db_open"); return 0; }
    if (db_is_open() != 1) { puts("FAIL is_open"); return 0; }

    // DROP 后重建保证可重复运行（DELETE 不重置自增器）
    if (db_exec("DROP TABLE IF EXISTS t_demo") < 0) { puts("FAIL drop"); return 0; }
    if (db_exec("CREATE TABLE t_demo(id INT AUTO_INCREMENT PRIMARY KEY, name VARCHAR(64))") < 0) { puts("FAIL create"); return 0; }

    if (db_exec("INSERT INTO t_demo(name) VALUES ('alice')") != 1) { puts("FAIL insert1"); return 0; }
    if (db_last_insert_id() != 1) { puts("FAIL insert_id1"); return 0; }
    if (db_exec("INSERT INTO t_demo(name) VALUES ('bob'), ('carol')") != 2) { puts("FAIL insert2"); return 0; }

    if (db_query("SELECT * FROM t_demo ORDER BY id") != 3) { puts("FAIL query rows"); return 0; }
    if (db_columns() != 2) { puts("FAIL columns"); return 0; }

    if (strcmp(db_col_name(0), "id") != 0) { puts("FAIL col_name0"); return 0; }
    if (strcmp(db_col_name(1), "name") != 0) { puts("FAIL col_name1"); return 0; }
    if (strcmp(db_cell(0, 0), "1") != 0) { puts("FAIL cell00"); return 0; }
    if (strcmp(db_cell(0, 1), "alice") != 0) { puts("FAIL cell01"); return 0; }
    if (strcmp(db_cell(2, 1), "carol") != 0) { puts("FAIL cell21"); return 0; }
    // 越界访问返回 0（空指针）
    if (db_cell(9, 0) != 0) { puts("FAIL cell oob"); return 0; }
    if (db_col_name(9) != 0) { puts("FAIL col_name oob"); return 0; }

    // 带 WHERE 的查询
    if (db_query("SELECT name FROM t_demo WHERE id = 2") != 1) { puts("FAIL query where"); return 0; }
    if (db_columns() != 1) { puts("FAIL where columns"); return 0; }
    if (strcmp(db_cell(0, 0), "bob") != 0) { puts("FAIL where cell"); return 0; }

    // 元数据
    if (db_has_table("t_demo") != 1) { puts("FAIL has_table"); return 0; }
    if (db_table_exists("t_demo") != 1) { puts("FAIL table_exists"); return 0; }
    if (db_has_table("nope") != 0) { puts("FAIL has_table no"); return 0; }
    if (db_table_exists("nope") != 0) { puts("FAIL table_exists no"); return 0; }

    // 持久化
    if (db_persist("t_demo") != 0) { puts("FAIL persist"); return 0; }
    if (db_persist("nope") != -1) { puts("FAIL persist no"); return 0; }
    if (db_persist_all() != 0) { puts("FAIL persist_all"); return 0; }

    // 错误信息（空串=无错误）
    if (strcmp(db_err(), "") != 0) { puts("FAIL err empty"); return 0; }

    db_close();
    puts("db OK");
    return 0;
}