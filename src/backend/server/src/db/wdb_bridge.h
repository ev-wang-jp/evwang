#ifndef EVWANG_WDB_BRIDGE_H
#define EVWANG_WDB_BRIDGE_H

/* 自研存储引擎 → C ABI 桥。
   供 W 标准库 std/db.w 的 @extern 绑定使用（生成的 C 代码直接调用）。
   所有字符串接口遵循"写入调用方缓冲区"约定，不返回动态分配内存。 */

#include <stdint.h>

#if defined(_WIN32)
#  define WDB_API
#else
#  define WDB_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* 打开/创建数据目录（首次调用创建并加载内置 schema）。0=成功，-1=失败。 */
int32_t WDB_API wdb_open(const char* dir);

/* 持久化全部表并关闭。0=成功。 */
int32_t WDB_API wdb_close(void);

/* 执行一条 SQL（DDL/DML/SELECT）。
   返回受影响行数（SELECT 返回行数）；失败返回 -1，错误信息写入 errbuf(≤errmax 字节含 '\0')。 */
int64_t WDB_API wdb_exec(const char* sql, char* errbuf, int32_t errmax);

/* 执行一条 SELECT：将列名与结果集缓存，返回行数（≥0）；失败返回 -1。
   errbuf 仅用于接收错误信息（成功时写空串）。 */
int32_t WDB_API wdb_query(const char* sql, char* errbuf, int32_t errmax);

/* 读取缓存的 SELECT 结果集的元信息与单元格。 */
int32_t WDB_API wdb_cols(void);
int32_t WDB_API wdb_rows(void);
/* 拷贝列名/单元格文本到调用方缓冲区，返回实际所需长度（不含 '\0'）；越界返回 -1。 */
int32_t WDB_API wdb_colname(int32_t c, char* buf, int32_t maxn);
int32_t WDB_API wdb_cell(int32_t r, int32_t c, char* buf, int32_t maxn);

/* 最近一次写操作的自增 ID / 受影响行数（wdb_exec 的返回值缓存）。 */
int64_t WDB_API wdb_last_insert_id(void);
int64_t WDB_API wdb_changes(void);

/* —— 扩展 C ABI（对齐 doc/kernel-assemble.md §4.11 std/db.w 完整 API）—— */

/* 引擎是否已打开（1=是，0=否）。 */
int32_t WDB_API wdb_is_open(void);

/* 表是否存在（1=是，0=否）。 */
int32_t WDB_API wdb_has_table(const char* name);
int32_t WDB_API wdb_table_exists(const char* name);

/* 持久化单表 / 全部表到磁盘；成功 0，失败（表不存在等）-1。 */
int32_t WDB_API wdb_persist(const char* table);
int32_t WDB_API wdb_persist_all(void);

/* 最近一次错误信息（引擎错误或 SQL 执行错误）；返回内部缓冲地址，空串=无错误。 */
const char* WDB_API wdb_err(void);

/* 返回缓存结果集的单元格/列名内部地址（0=越界/未查询）；下次查询前有效。 */
const char* WDB_API wdb_cell_ptr(int32_t r, int32_t c);
const char* WDB_API wdb_colname_ptr(int32_t c);

#ifdef __cplusplus
}
#endif

#endif  /* EVWANG_WDB_BRIDGE_H */