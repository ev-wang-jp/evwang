#include "db/engine_conn.h"

#include "util/log.h"

namespace evwang::db {

bool Conn::query(const std::string& sql, std::vector<Row>& rows) {
    std::vector<std::vector<std::string>> r;
    if (!Engine::instance().query(sql, r)) {
        err_ = "db query failed: " + sql;
        log::error(err_);
        return false;
    }
    rows.clear();
    rows.reserve(r.size());
    for (auto& v : r) {
        Row x;
        x.values = std::move(v);
        rows.push_back(std::move(x));
    }
    err_.clear();
    return true;
}

int64_t Conn::exec(const std::string& sql) {
    int64_t n = Engine::instance().exec(sql);
    if (n < 0) {
        err_ = "db exec failed: " + sql;
        log::error(err_);
        return -1;
    }
    err_.clear();
    return n;
}

std::string Conn::lastInsertId() {
    return std::to_string(Engine::instance().lastInsertId());
}

Conn Pool::acquire(const DbConfig& cfg) {
    return Conn(cfg);
}

}  // namespace evwang::db