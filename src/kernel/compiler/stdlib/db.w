// std/db.w — 标准库：自研单文件表引擎（跨平台 C++ 后端已实现，W 侧只绑 ABI）
// 引擎源码：src/backend/common/db/engine.cpp，链接时自动注入
// 结果集在引擎内部持久缓存，db_cell/db_col_name 返回内部缓冲地址，
// 下次 db_query 前有效；W 侧无生命周期所有权问题。

@extern w32  wdb_open(wstring dir);
@extern w32  wdb_close();
@extern w64  wdb_exec(wstring sql, wstring errbuf, w32 errmax);
@extern w32  wdb_query(wstring sql, wstring errbuf, w32 errmax);
@extern w32  wdb_cols();
@extern w64  wdb_last_insert_id();
@extern w32  wdb_is_open();
@extern w32  wdb_has_table(wstring name);
@extern w32  wdb_table_exists(wstring name);
@extern w32  wdb_persist(wstring table);
@extern w32  wdb_persist_all();
@extern wstring wdb_err();
@extern wstring wdb_cell_ptr(w32 r, w32 c);
@extern wstring wdb_colname_ptr(w32 c);

// 错误信息接收缓冲（db_exec/db_query 内部使用）
uw8 _dberr[256];

// 打开数据目录并加载/初始化内置 schema；成功 0，失败非 0
w32 db_open(wstring dir) {
    return wdb_open(dir);
}

// 持久化全部表并关闭；返回 0
w32 db_close() {
    return wdb_close();
}

// 是否已打开（1=是，0=否）
w32 db_is_open() {
    return wdb_is_open();
}

// 不返回行的 SQL（DDL/DML），返回受影响行数；失败返回 -1
w64 db_exec(wstring sql) {
    wptr eb = &_dberr[0];
    return wdb_exec(sql, eb, 256);
}

// SELECT 类查询：执行并填充结果集；返回行数；失败返回 -1
w32 db_query(wstring sql) {
    wptr eb = &_dberr[0];
    return wdb_query(sql, eb, 256);
}

// 结果集列数（每次 db_query 后生效）
w32 db_columns() {
    return wdb_cols();
}

// 结果集列名（返回内部缓冲地址；越界返回 0）
wstring db_col_name(w32 c) {
    return wdb_colname_ptr(c);
}

// 结果集单元格（返回内部缓冲地址；越界返回 0）
wstring db_cell(w32 row, w32 c) {
    return wdb_cell_ptr(row, c);
}

// 最近一次 INSERT 的自增 ID
w64 db_last_insert_id() {
    return wdb_last_insert_id();
}

// 表是否存在（1=是，0=否）
w32 db_has_table(wstring name) {
    return wdb_has_table(name);
}

w32 db_table_exists(wstring name) {
    return wdb_table_exists(name);
}

// 持久化单表 / 全部表到磁盘；成功 0，失败 -1
w32 db_persist(wstring table) {
    return wdb_persist(table);
}

w32 db_persist_all() {
    return wdb_persist_all();
}

// 最近一次错误信息（空串=无错误）
wstring db_err() {
    return wdb_err();
}