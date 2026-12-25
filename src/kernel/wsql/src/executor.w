// wsql/src/executor.w -- SQL 执行器
//
// 接收 parser 解析出的语句，调用 storage 执行。

import std.io;
import parser;
import storage;

// 输出字符串（直接用 w_plat_putchar，避免 W 函数包装 bug）
w64 exec_print_str(w8* s) {
    w64 k = 0;
    while (s[k] != 0) {
        w_plat_putchar(s[k]);
        k = k + 1;
    }
    return 0;
}

// 查找列名在表中的索引，返回 -1 表示未找到
w64 exec_find_col(w64 tbl_idx, w8* col_name) {
    w64 c = 0;
    w64 j = 0;
    w64 eq = 1;
    while (c < tbl_col_count[tbl_idx]) {
        // 比较 g_col_names[c] 与 col_name
        eq = 1;
        j = 0;
        while (g_col_names[c][j] != 0 || col_name[j] != 0) {
            if (g_col_names[c][j] != col_name[j]) { eq = 0; break; }
            j = j + 1;
        }
        if (eq == 1) { return c; }
        c = c + 1;
    }
    return -1;
}

w64 executor_run() {
    if (g_stmt_type == STMT_CREATE) {
        w64 idx = storage_create(g_table_name, g_col_count);
        if (idx >= 0) {
            w_plat_puts("Table created.");
        } else {
            w_plat_puts("Error: table already exists or too many tables.");
        }
        return 0;
    }

    if (g_stmt_type == STMT_INSERT) {
        w64 idx = storage_find_table(g_table_name);
        if (idx < 0) {
            w_plat_puts("Error: table not found.");
            return -1;
        }
        w64 rc = storage_insert(idx, g_val_count);
        if (rc == 0) {
            w_plat_puts("1 row inserted.");
        } else {
            w_plat_puts("Error: insert failed.");
        }
        return 0;
    }

    if (g_stmt_type == STMT_SELECT) {
        w64 idx = storage_find_table(g_table_name);
        if (idx < 0) {
            w_plat_puts("Error: table not found.");
            return -1;
        }

        // 打印列名分隔线
        w_plat_puts("---");

        // 确定 WHERE 列索引
        w64 where_col_idx = -1;
        if (g_where_col[0] != 0) {
            where_col_idx = exec_find_col(idx, g_where_col);
        }

        // 遍历行
        w64 r = 0;
        w64 matched = 0;
        w64 show = 1;
        w64 c2 = 0;
        w64 k = 0;
        while (r < row_count[idx]) {
            // 检查 WHERE 条件
            show = 1;
            if (where_col_idx >= 0) {
                // 比较 row_data[idx][r][where_col_idx] 与 g_where_val
                k = 0;
                while (row_data[idx][r][where_col_idx][k] != 0 || g_where_val[k] != 0) {
                    if (row_data[idx][r][where_col_idx][k] != g_where_val[k]) { show = 0; break; }
                    k = k + 1;
                }
            }

            if (show == 1) {
                // 打印这一行的所有列
                c2 = 0;
                while (c2 < tbl_col_count[idx]) {
                    exec_print_str(row_data[idx][r][c2]);
                    if (c2 < tbl_col_count[idx] - 1) {
                        exec_print_str(" | ");
                    }
                    c2 = c2 + 1;
                }
                w_plat_puts("");
                matched = matched + 1;
            }
            r = r + 1;
        }

        // 打印行数
        w_plat_puts("rows returned.");
        return 0;
    }

    if (g_stmt_type == STMT_DROP) {
        w64 idx = storage_find_table(g_table_name);
        if (idx < 0) {
            w_plat_puts("Error: table not found.");
            return -1;
        }
        storage_drop(idx);
        w_plat_puts("Table dropped.");
        return 0;
    }

    if (g_stmt_type == STMT_SHOW) {
        w_plat_puts("Tables:");
        w64 i = 0;
        while (i < tbl_count) {
            w_plat_puts(tbl_names[i]);
            i = i + 1;
        }
        return 0;
    }

    w_plat_puts("Error: unknown statement.");
    return -1;
}