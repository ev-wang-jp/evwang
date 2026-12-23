// wdb_bridge.cpp — 自研存储引擎的 C ABI 桥，供 W 标准库 std/db.w 绑定。
// 编译为 wdb.dll / libwdb.so（extern "C" 导出，无第三方依赖）。
#define WDB_BUILD_DLL
#include "db/wdb_bridge.h"

#include <cstring>
#include <string>
#include <vector>

#include "db/engine.h"
#include "db/runtime.h"

using namespace evwang::db;

namespace {
// 单例引擎（单线程访问模型，与后端服务器一致）
Engine& eng() { return Engine::instance(); }

// 最近一次 wdb_query 的缓存结果
std::vector<std::string> g_cols;
std::vector<std::vector<std::string>> g_rows;
int64_t g_lastChanged = 0;   // 最近一次写操作受影响行数
std::string g_lastErr;       // 最近一次错误信息（exec/query 失败时设置）

int32_t putStr(const std::string& s, char* buf, int32_t maxn) {
    if (!buf || maxn <= 0) return -1;
    size_t need = s.size();
    size_t n = need + 1 <= (size_t)maxn ? need : (size_t)maxn - 1;
    std::memcpy(buf, s.data(), n);
    buf[n] = '\0';
    return (int32_t)need;
}
}  // namespace

extern "C" {

int32_t wdb_open(const char* dir) {
    if (!dir) return -1;
    return eng().open(dir) ? 0 : -1;
}

int32_t wdb_close(void) {
    eng().persistAll();
    return 0;
}

int64_t wdb_exec(const char* sql, char* errbuf, int32_t errmax) {
    if (!sql) { g_lastErr = "null sql"; if (errbuf && errmax > 0) putStr(g_lastErr, errbuf, errmax); return -1; }
    std::vector<std::vector<std::string>> rows;
    int64_t r = execSql(eng(), sql, rows);
    if (r < 0) { g_lastErr = "sql error"; if (errbuf && errmax > 0) putStr(g_lastErr, errbuf, errmax); return -1; }
    if (errbuf && errmax > 0) errbuf[0] = '\0';
    g_lastChanged = r;
    g_lastErr.clear();
    return r;
}

int32_t wdb_query(const char* sql, char* errbuf, int32_t errmax) {
    if (!sql) { g_lastErr = "null sql"; if (errbuf && errmax > 0) putStr(g_lastErr, errbuf, errmax); return -1; }
    g_cols.clear();
    g_rows.clear();
    int64_t r = execSqlCols(eng(), sql, g_cols, g_rows);
    if (r < 0) { g_lastErr = "sql error"; if (errbuf && errmax > 0) putStr(g_lastErr, errbuf, errmax); return -1; }
    if (errbuf && errmax > 0) errbuf[0] = '\0';
    g_lastErr.clear();
    return (int32_t)r;
}

int32_t wdb_cols(void) { return (int32_t)g_cols.size(); }
int32_t wdb_rows(void) { return (int32_t)g_rows.size(); }

int32_t wdb_colname(int32_t c, char* buf, int32_t maxn) {
    if (c < 0 || (size_t)c >= g_cols.size()) return -1;
    return putStr(g_cols[c], buf, maxn);
}

int32_t wdb_cell(int32_t r, int32_t c, char* buf, int32_t maxn) {
    if (r < 0 || (size_t)r >= g_rows.size()) return -1;
    const auto& row = g_rows[r];
    if (c < 0 || (size_t)c >= row.size()) return -1;
    return putStr(row[c], buf, maxn);
}

int64_t wdb_last_insert_id(void) { return eng().lastInsertId(); }
int64_t wdb_changes(void) { return g_lastChanged; }

int32_t wdb_is_open(void) { return eng().isOpen() ? 1 : 0; }

int32_t wdb_has_table(const char* name) {
    if (!name) return 0;
    return eng().hasTable(name) ? 1 : 0;
}

int32_t wdb_table_exists(const char* name) {
    if (!name) return 0;
    return eng().hasTable(name) ? 1 : 0;
}

int32_t wdb_persist(const char* table) {
    if (!table || !eng().hasTable(table)) return -1;
    eng().persist(table);
    return 0;
}

int32_t wdb_persist_all(void) {
    eng().persistAll();
    return 0;
}

const char* wdb_err(void) {
    if (!g_lastErr.empty()) return g_lastErr.c_str();
    static std::string buf;
    buf = eng().err();
    return buf.c_str();
}

const char* wdb_cell_ptr(int32_t r, int32_t c) {
    if (r < 0 || (size_t)r >= g_rows.size()) return nullptr;
    const auto& row = g_rows[r];
    if (c < 0 || (size_t)c >= row.size()) return nullptr;
    return row[c].c_str();
}

const char* wdb_colname_ptr(int32_t c) {
    if (c < 0 || (size_t)c >= g_cols.size()) return nullptr;
    return g_cols[c].c_str();
}

}  // extern "C"