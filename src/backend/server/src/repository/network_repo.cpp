#include "repository/network_repo.h"

#include "db/db_util.h"

namespace evwang {

int64_t NetworkRepo::create(const NetworkSite& s) {
    std::string sql =
        "INSERT INTO network_sites (name,type,bind,port,root_path,spa,target,enabled) "
        "VALUES ('" + db::escape(conn_.raw(), s.name) + "','" +
        db::escape(conn_.raw(), s.type) + "','" +
        db::escape(conn_.raw(), s.bind) + "'," + std::to_string(s.port) + ",'" +
        db::escape(conn_.raw(), s.root_path) + "'," + std::to_string(s.spa) + ",'" +
        db::escape(conn_.raw(), s.target) + "'," + std::to_string(s.enabled) + ")";
    if (conn_.exec(sql) < 0) return -1;
    return (int64_t)std::stoll(conn_.lastInsertId());
}

static NetworkSite rowToSite(const db::Row& r) {
    NetworkSite s;
    if (r.values.size() >= 11) {
        s.id = r.values[0].empty() ? 0 : std::stoll(r.values[0]);
        s.name = r.values[1];
        s.type = r.values[2];
        s.bind = r.values[3];
        s.port = r.values[4].empty() ? 0 : std::stoi(r.values[4]);
        s.root_path = r.values[5];
        s.spa = r.values[6].empty() ? 0 : std::stoi(r.values[6]);
        s.target = r.values[7];
        s.enabled = r.values[8].empty() ? 0 : std::stoi(r.values[8]);
        s.created_at = r.values[9];
    }
    return s;
}

static const char* kSel =
    "SELECT id,name,type,bind,port,root_path,spa,target,enabled,created_at FROM network_sites ";

std::optional<NetworkSite> NetworkRepo::findById(int64_t id) {
    std::vector<db::Row> rows;
    if (!conn_.query(std::string(kSel) + "WHERE id=" + std::to_string(id) + " LIMIT 1", rows) ||
        rows.empty())
        return std::nullopt;
    return rowToSite(rows[0]);
}

std::vector<NetworkSite> NetworkRepo::listAll() {
    std::vector<NetworkSite> out;
    std::vector<db::Row> rows;
    if (!conn_.query(std::string(kSel) + "ORDER BY id ASC", rows)) return out;
    for (auto& r : rows) out.push_back(rowToSite(r));
    return out;
}

std::vector<NetworkSite> NetworkRepo::listEnabled() {
    std::vector<NetworkSite> out;
    std::vector<db::Row> rows;
    if (!conn_.query(std::string(kSel) + "WHERE enabled=1 ORDER BY id ASC", rows)) return out;
    for (auto& r : rows) out.push_back(rowToSite(r));
    return out;
}

bool NetworkRepo::update(const NetworkSite& s) {
    std::string sql =
        "UPDATE network_sites SET name='" + db::escape(conn_.raw(), s.name) +
        "', type='" + db::escape(conn_.raw(), s.type) +
        "', bind='" + db::escape(conn_.raw(), s.bind) +
        "', port=" + std::to_string(s.port) +
        ", root_path='" + db::escape(conn_.raw(), s.root_path) +
        "', spa=" + std::to_string(s.spa) +
        ", target='" + db::escape(conn_.raw(), s.target) +
        "', enabled=" + std::to_string(s.enabled) +
        " WHERE id=" + std::to_string(s.id);
    return conn_.exec(sql) >= 0;
}

bool NetworkRepo::setEnabled(int64_t id, int enabled) {
    std::string sql = "UPDATE network_sites SET enabled=" + std::to_string(enabled) +
                      " WHERE id=" + std::to_string(id);
    return conn_.exec(sql) >= 0;
}

bool NetworkRepo::remove(int64_t id) {
    return conn_.exec("DELETE FROM network_sites WHERE id=" + std::to_string(id)) >= 0;
}

}  // namespace evwang