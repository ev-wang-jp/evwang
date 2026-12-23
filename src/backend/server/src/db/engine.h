#ifndef EVWANG_SQL_ENGINE_H
#define EVWANG_SQL_ENGINE_H

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace evwang::db {

// 列定义（内存表）
struct ColumnDef {
    std::string name;
    bool not_null = false;
    std::string default_;       // 默认值原文（'' 表示无显式默认）
    bool has_default = false;   // 是否有显式默认
    bool auto_incr = false;     // AUTO_INCREMENT
};

// 内存表
struct Table {
    std::string name;
    std::vector<ColumnDef> cols;
    std::map<std::string, size_t> colIndex;
    // 每一行与 cols 顺序对齐；缺失单元格用空串表示 NULL
    std::vector<std::vector<std::string>> rows;
    int64_t next_id = 1;                       // AUTO_INCREMENT 自增器
    std::vector<std::vector<std::string>> uniqueKeys;  // 每组是列名集合

    std::string cell(size_t row, const std::string& col) const;
    bool hasColumn(const std::string& c) const { return colIndex.count(c) != 0; }
};

// 自研 SQL 存储引擎（单连接、受外层 g_dbMutex 保护的单线程访问模型，无需内部锁）
class Engine {
public:
    static Engine& instance();

    // 打开数据目录并加载 / 初始化内置 schema。仅首次调用生效。
    bool open(const std::string& dataDir);
    bool isOpen() const { return open_; }
    const std::string& dir() const { return dir_; }
    std::string err() const { return err_; }

    // SELECT 等返回结果集
    bool query(const std::string& sql, std::vector<std::vector<std::string>>& rows);
    // INSERT/UPDATE/DELETE/DDL，返回受影响行数；失败返回 -1
    int64_t exec(const std::string& sql);
    int64_t lastInsertId() const { return last_insert_; }

    // ---- 供 SQL 运行时访问 ----
    bool hasTable(const std::string& name) const;
    Table* table(const std::string& name);
    Table* createTable(const std::string& name, std::vector<ColumnDef>& cols,
                       std::vector<std::vector<std::string>> uniqueKeys = {});
    bool dropTable(const std::string& name);
    bool addColumn(const std::string& table, const ColumnDef& col);
    std::vector<std::string> tableNames() const;

    // 供 SQL 运行时回写自增串 / 记录 schema 名（信息模式用）
    void setLastInsertId(int64_t v) { last_insert_ = v; }
    void setSchemaName(const std::string& s) { schema_name_ = s; }
    const std::string& schemaName() const { return schema_name_; }

    // ---- 持久化 ----
    void persist(const std::string& table);
    void persistAll();

private:
    Engine() = default;
    bool loadFromDisk();
    void bootstrapSchema();
    void repairAutoIds();
    bool open_ = false;
    std::string dir_;
    std::string err_;
    std::string schema_name_ = "evwang";
    int64_t last_insert_ = 0;
    std::map<std::string, std::unique_ptr<Table>> tables_;
};

}  // namespace evwang::db

#endif  // EVWANG_SQL_ENGINE_H