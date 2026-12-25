// wsql/src/storage.w -- 内存表存储引擎
//
// 简化的内存表存储：表定义 + 行数据全部在内存。

import parser;

// 最多 8 张表，每张表最多 64 行，每行最多 16 列
w64 MAX_TABLES = 8;
w64 MAX_ROWS = 64;
w64 MAX_COLS = 16;

// 表定义
w8 tbl_names[MAX_TABLES][128];
w64 tbl_col_names[MAX_TABLES][MAX_COLS][64]; // 指针指向 parser 的 col_names
w64 tbl_col_count[MAX_TABLES];
w64 tbl_count;

// 行数据: rows[table][row][col] = 值字符串
w8 row_data[MAX_TABLES][MAX_ROWS][MAX_COLS][128];
w64 row_count[MAX_TABLES];

// 查找表，返回索引或 -1
w64 storage_find_table(w8* name) {
    w64 i = 0;
    while (i < tbl_count) {
        w64 eq = 1;
        w64 j = 0;
        while (name[j] != 0 || tbl_names[i][j] != 0) {
            if (name[j] != tbl_names[i][j]) { eq = 0; break; }
            j = j + 1;
        }
        if (eq == 1) { return i; }
        i = i + 1;
    }
    return -1;
}

// CREATE TABLE
w64 storage_create(w8* name, w64 col_count) {
    if (tbl_count >= MAX_TABLES) { return -1; }
    w64 idx = storage_find_table(name);
    if (idx >= 0) { return -1; } // 表已存在

    idx = tbl_count;
    w64 i = 0;
    while (name[i] != 0 && i < 127) { tbl_names[idx][i] = name[i]; i = i + 1; }
    tbl_names[idx][i] = 0;
    tbl_col_count[idx] = col_count;
    row_count[idx] = 0;
    tbl_count = tbl_count + 1;
    return idx;
}

// INSERT
w64 storage_insert(w64 tbl_idx, w64 val_count) {
    if (tbl_idx < 0 || tbl_idx >= MAX_TABLES) { return -1; }
    if (row_count[tbl_idx] >= MAX_ROWS) { return -1; }

    w64 row = row_count[tbl_idx];
    w64 c = 0;
    while (c < val_count && c < MAX_COLS) {
        w64 j = 0;
        while (g_values[c][j] != 0 && j < 127) {
            row_data[tbl_idx][row][c][j] = g_values[c][j];
            j = j + 1;
        }
        row_data[tbl_idx][row][c][j] = 0;
        c = c + 1;
    }
    row_count[tbl_idx] = row_count[tbl_idx] + 1;
    return 0;
}

// DROP TABLE
w64 storage_drop(w64 tbl_idx) {
    if (tbl_idx < 0 || tbl_idx >= MAX_TABLES) { return -1; }
    // 简单删除：把最后一张表移过来
    if (tbl_idx < tbl_count - 1) {
        w64 last = tbl_count - 1;
        w64 i = 0;
        while (i < 128) { tbl_names[tbl_idx][i] = tbl_names[last][i]; i = i + 1; }
        tbl_col_count[tbl_idx] = tbl_col_count[last];
        row_count[tbl_idx] = row_count[last];
        // 复制行数据
        w64 r = 0;
        while (r < MAX_ROWS) {
            w64 c2 = 0;
            while (c2 < MAX_COLS) {
                w64 j = 0;
                while (j < 128) {
                    row_data[tbl_idx][r][c2][j] = row_data[last][r][c2][j];
                    j = j + 1;
                }
                c2 = c2 + 1;
            }
            r = r + 1;
        }
    }
    tbl_count = tbl_count - 1;
    return 0;
}