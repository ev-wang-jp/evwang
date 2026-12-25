// wsql/src/parser.w -- SQL 语法分析器
//
// 解析 CREATE TABLE / INSERT / SELECT 语句。

import lexer;

// 语句类型
w64 STMT_NONE = 0;
w64 STMT_CREATE = 1;
w64 STMT_INSERT = 2;
w64 STMT_SELECT = 3;
w64 STMT_DROP = 4;
w64 STMT_SHOW = 5;

// 解析后的语句结构（全局简化版）
// create:  table_name, col_count, col_names[], col_types[]
// insert:  table_name, val_count, values[]
// select:  table_name, where_col, where_val

w8 g_table_name[128];
w8 g_col_names[16][64];
w64 g_col_count;
w8 g_values[16][128];
w64 g_val_count;
w8 g_where_col[64];
w8 g_where_val[128];
w64 g_stmt_type;

// 从 token 流解析
// 返回 1=成功, 0=失败
w64 parse(w8* sql) {
    g_stmt_type = STMT_NONE;
    g_col_count = 0;
    g_val_count = 0;

    w64 pos = 0;
    w64 i = 0;
    w8 tok[256];
    w64 tt = lex_next(sql, &pos, tok);

    if (tt == TT_EOF) { return 0; }

    // CREATE TABLE
    if (tok_eq(tok, "CREATE") == 1) {
        tt = lex_next(sql, &pos, tok);
        if (tt != TT_WORD || tok_eq(tok, "TABLE") == 0) { return 0; }

        tt = lex_next(sql, &pos, tok);
        if (tt != TT_WORD) { return 0; }
        // 复制表名
        i = 0;
        while (tok[i] != 0 && i < 127) { g_table_name[i] = tok[i]; i = i + 1; }
        g_table_name[i] = 0;

        tt = lex_next(sql, &pos, tok);
        if (tt != TT_LPAREN) { return 0; }

        // 解析列定义: name TYPE, name TYPE, ...
        g_col_count = 0;
        while (1) {
            tt = lex_next(sql, &pos, tok);
            if (tt != TT_WORD) { break; }
            i = 0;
            while (tok[i] != 0 && i < 63) { g_col_names[g_col_count][i] = tok[i]; i = i + 1; }
            g_col_names[g_col_count][i] = 0;

            tt = lex_next(sql, &pos, tok); // 跳过类型 (INT/TEXT)
            g_col_count = g_col_count + 1;
            if (g_col_count >= 16) { break; }

            tt = lex_next(sql, &pos, tok);
            if (tt == TT_RPAREN) { break; }
            if (tt != TT_COMMA) { break; }
        }

        g_stmt_type = STMT_CREATE;
        return 1;
    }

    // INSERT INTO
    if (tok_eq(tok, "INSERT") == 1) {
        tt = lex_next(sql, &pos, tok);
        if (tt != TT_WORD || tok_eq(tok, "INTO") == 0) { return 0; }

        tt = lex_next(sql, &pos, tok);
        if (tt != TT_WORD) { return 0; }
        i = 0;
        while (tok[i] != 0 && i < 127) { g_table_name[i] = tok[i]; i = i + 1; }
        g_table_name[i] = 0;

        tt = lex_next(sql, &pos, tok); // VALUES
        if (tt != TT_WORD || tok_eq(tok, "VALUES") == 0) { return 0; }

        tt = lex_next(sql, &pos, tok);
        if (tt != TT_LPAREN) { return 0; }

        g_val_count = 0;
        while (1) {
            tt = lex_next(sql, &pos, tok);
            if (tt == TT_RPAREN) { break; }
            if (tt == TT_COMMA) { continue; }

            i = 0;
            while (tok[i] != 0 && i < 127) { g_values[g_val_count][i] = tok[i]; i = i + 1; }
            g_values[g_val_count][i] = 0;
            g_val_count = g_val_count + 1;
            if (g_val_count >= 16) { break; }
        }

        g_stmt_type = STMT_INSERT;
        return 1;
    }

    // SELECT
    if (tok_eq(tok, "SELECT") == 1) {
        // 跳过列名列表 (简化: * 或 name, name)
        while (1) {
            tt = lex_next(sql, &pos, tok);
            if (tt == TT_WORD && tok_eq(tok, "FROM") == 1) { break; }
            if (tt == TT_SEMI || tt == TT_EOF) { break; }
        }

        tt = lex_next(sql, &pos, tok);
        if (tt != TT_WORD) { return 0; }
        i = 0;
        while (tok[i] != 0 && i < 127) { g_table_name[i] = tok[i]; i = i + 1; }
        g_table_name[i] = 0;

        // 可选 WHERE
        tt = lex_next(sql, &pos, tok);
        if (tt == TT_WORD && tok_eq(tok, "WHERE") == 1) {
            tt = lex_next(sql, &pos, tok);
            i = 0;
            while (tok[i] != 0 && i < 63) { g_where_col[i] = tok[i]; i = i + 1; }
            g_where_col[i] = 0;

            tt = lex_next(sql, &pos, tok); // =

            tt = lex_next(sql, &pos, tok);
            i = 0;
            while (tok[i] != 0 && i < 127) { g_where_val[i] = tok[i]; i = i + 1; }
            g_where_val[i] = 0;
        }

        g_stmt_type = STMT_SELECT;
        return 1;
    }

    // DROP TABLE
    if (tok_eq(tok, "DROP") == 1) {
        tt = lex_next(sql, &pos, tok);
        if (tt != TT_WORD || tok_eq(tok, "TABLE") == 0) { return 0; }
        tt = lex_next(sql, &pos, tok);
        if (tt != TT_WORD) { return 0; }
        i = 0;
        while (tok[i] != 0 && i < 127) { g_table_name[i] = tok[i]; i = i + 1; }
        g_table_name[i] = 0;
        g_stmt_type = STMT_DROP;
        return 1;
    }

    // SHOW TABLES
    if (tok_eq(tok, "SHOW") == 1) {
        g_stmt_type = STMT_SHOW;
        return 1;
    }

    return 0;
}