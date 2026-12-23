#ifndef EVWANG_DB_H
#define EVWANG_DB_H

#include <cstdint>
#include <string>
#include <vector>

#include "config/config.h"
#include "db/engine.h"

// 自研存储引擎：不再依赖 MySQL。此处保留不透明指针以兼容旧接口签名（raw()）。
struct MYSQL;

namespace evwang::db {

struct Row {
    std::vector<std::string> values;  // 与列顺序一致
    // 按列名访问（依赖结果的列名缓存顺序）
    bool get(size_t i, std::string& out) const {
        if (i >= values.size()) return false;
        out = values[i];
        return true;
    }
};

class Conn {
public:
    explicit Conn(const DbConfig& cfg) { (void)cfg; }
    ~Conn() = default;
    // 自研引擎无需网络连接；已打开即视为成功
    bool connect() { return Engine::instance().isOpen(); }
    // 查询，返回结果行；失败返回 false
    bool query(const std::string& sql, std::vector<Row>& rows);
    // 当前连接自增串
    std::string lastInsertId();
    // 更新/插入/删除，返回受影响行数；失败返回 -1
    int64_t exec(const std::string& sql);
    const std::string& err() const { return err_; }
    bool isConnected() const { return Engine::instance().isOpen(); }
    bool ping() { return Engine::instance().isOpen(); }
    // 保留签名以兼容旧调用；返回值不再有意义，escape 不再使用
    MYSQL* raw() { return nullptr; }

private:
    std::string err_;
};

// 简单连接池（保留签名兼容）
class Pool {
public:
    Conn acquire(const DbConfig& cfg);
};

}  // namespace evwang::db

#endif  // EVWANG_DB_H