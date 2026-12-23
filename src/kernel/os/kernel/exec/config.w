w64 CFG_MAX = 64;
w8 cfg_key_pool[4096];
w8 cfg_val_pool[8192];
w64 cfg_count = 0;

w64 kstr_eq(wstring a, wstring b) {
    if (e2_len(a) != e2_len(b)) { return 0; }
    return str_eq1(a, b);
}

w64 kcfg_find(wstring key) {
    w64 i = 0;
    while (i < cfg_count) {
        if (kstr_eq(cfg_key_pool + i * 64, key) == 1) {
            return i;
        }
        i = i + 1;
    }
    return 0xFFFFFFFFFFFFFFFF;
}

w64 kcfg_set(wstring key, wstring val) {
    w64 kl = e2_len(key);
    w64 vl = e2_len(val);
    if (kl == 0 || kl > 63) { return ERR_INVAL; }
    if (vl > 127) { return ERR_INVAL; }
    w64 idx = kcfg_find(key);
    if (idx == 0xFFFFFFFFFFFFFFFF) {
        if (cfg_count >= CFG_MAX) { return ERR_NOMEM; }
        idx = cfg_count;
        cfg_count = cfg_count + 1;
    }
    w64 i = 0;
    while (i <= kl) { cfg_key_pool[idx * 64 + i] = key[i]; i = i + 1; }
    i = 0;
    while (i <= vl) { cfg_val_pool[idx * 128 + i] = val[i]; i = i + 1; }
    return ERR_NONE;
}

w8 cfg_scratch_key[64];
w8 cfg_scratch_val[128];

w64 cfg_user_str(w64 uva, wstring dst, w64 max) {
    w64 n = 0;
    while (n + 1 < max) {
        w8 c = user_buf_get(uva + n);
        if (c == 0) { break; }
        dst[n] = c;
        n = n + 1;
    }
    dst[n] = 0;
    return n;
}

// ============================================================
// [EXECUTIVE] Table Engine 通用表引擎（MySQL 内核化，简化关系模型）
//   表：最多 16 张；每表最多 64 行；行数据为 CSV 文本（<=256B）。
//   列定义以 "col1,col2,..." 逗号分隔文本存储。
//   db_create / db_insert / db_select / db_delete 提供结构化访问，
//   与既有 cfg_get/cfg_set 键值配置共享同一内核数据库层，接口独立兼容。
// ============================================================
w64 DB_MAX_TABLES = 16;
w64 DB_MAX_ROWS = 64;
w64 DB_ROW_SZ = 256;
w64 DB_NAME_SZ = 32;
w64 DB_COLDEF_SZ = 128;

w8  db_tab_name[16 * 32];
w8  db_col_def[16 * 128];
w64 db_row_count[16];
w8  db_rows[16 * 64 * 256];
w8  db_scratch_out[4096];

w64 db_find(wstring name) {
    w64 i = 0;
    while (i < DB_MAX_TABLES) {
        if (db_tab_name[i * DB_NAME_SZ] != 0) {
            if (kstr_eq(db_tab_name + i * DB_NAME_SZ, name) == 1) {
                return i;
            }
        }
        i = i + 1;
    }
    return 0xFFFFFFFFFFFFFFFF;
}

w64 db_create(wstring name, wstring coldef) {
    w64 nl = e2_len(name);
    if (nl == 0 || nl >= DB_NAME_SZ) { return ERR_INVAL; }
    if (db_find(name) != 0xFFFFFFFFFFFFFFFF) { return ERR_EXIST; }
    w64 i = 0;
    while (i < DB_MAX_TABLES) {
        if (db_tab_name[i * DB_NAME_SZ] == 0) {
            w64 j = 0;
            while (j <= nl) { db_tab_name[i * DB_NAME_SZ + j] = name[j]; j = j + 1; }
            w64 cl = e2_len(coldef);
            if (cl > DB_COLDEF_SZ - 1) { cl = DB_COLDEF_SZ - 1; }
            j = 0;
            while (j < cl) { db_col_def[i * DB_COLDEF_SZ + j] = coldef[j]; j = j + 1; }
            db_col_def[i * DB_COLDEF_SZ + j] = 0;
            db_row_count[i] = 0;
            return ERR_NONE;
        }
        i = i + 1;
    }
    return ERR_NOMEM;
}

w64 db_insert(wstring name, wstring row) {
    w64 idx = db_find(name);
    if (idx == 0xFFFFFFFFFFFFFFFF) { return ERR_NOENT; }
    if (db_row_count[idx] >= DB_MAX_ROWS) { return ERR_NOSPC; }
    w64 rl = e2_len(row);
    if (rl > DB_ROW_SZ - 1) { rl = DB_ROW_SZ - 1; }
    w64 r = db_row_count[idx];
    w64 base = (idx * DB_MAX_ROWS + r) * DB_ROW_SZ;
    w64 i = 0;
    while (i < rl) { db_rows[base + i] = row[i]; i = i + 1; }
    db_rows[base + i] = 0;
    db_row_count[idx] = r + 1;
    return ERR_NONE;
}

// 把整张表序列化为 CSV 文本到 db_scratch_out，返回字节数（不含结尾 0）。
w64 db_select(wstring name) {
    w64 idx = db_find(name);
    if (idx == 0xFFFFFFFFFFFFFFFF) { return 0; }
    w64 n = 0;
    w64 ci = 0;
    while (db_col_def[idx * DB_COLDEF_SZ + ci] != 0 && n < 4095) {
        db_scratch_out[n] = db_col_def[idx * DB_COLDEF_SZ + ci];
        n = n + 1;
        ci = ci + 1;
    }
    if (n < 4095) { db_scratch_out[n] = 13; n = n + 1; }
    if (n < 4095) { db_scratch_out[n] = 10; n = n + 1; }
    w64 r = 0;
    while (r < db_row_count[idx]) {
        w64 base = (idx * DB_MAX_ROWS + r) * DB_ROW_SZ;
        w64 i = 0;
        while (db_rows[base + i] != 0 && n < 4095) {
            db_scratch_out[n] = db_rows[base + i];
            n = n + 1;
            i = i + 1;
        }
        if (n < 4095) { db_scratch_out[n] = 13; n = n + 1; }
        if (n < 4095) { db_scratch_out[n] = 10; n = n + 1; }
        r = r + 1;
    }
    db_scratch_out[n] = 0;
    return n;
}

w64 db_delete(wstring name) {
    w64 idx = db_find(name);
    if (idx == 0xFFFFFFFFFFFFFFFF) { return ERR_NOENT; }
    db_tab_name[idx * DB_NAME_SZ] = 0;
    db_row_count[idx] = 0;
    return ERR_NONE;
}