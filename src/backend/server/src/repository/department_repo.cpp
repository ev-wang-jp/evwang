#include "repository/department_repo.h"

#include <optional>

#include "db/db_util.h"

namespace evwang {

std::vector<DepartmentRecord> DepartmentRepo::listAll() {
    std::vector<DepartmentRecord> out;
    std::string sql = "SELECT id,parent_id,name,description,created_by,created_at FROM departments ORDER BY id";
    std::vector<db::Row> rows;
    if (!conn_.query(sql, rows)) return out;
    for (auto& r : rows) {
        if (r.values.size() >= 6) {
            DepartmentRecord d;
            d.id = r.values[0].empty() ? 0 : std::stoll(r.values[0]);
            d.parent_id = r.values[1].empty() ? 0 : std::stoll(r.values[1]);
            d.name = r.values[2];
            d.description = r.values[3];
            d.created_by = r.values[4].empty() ? 0 : std::stoll(r.values[4]);
            d.created_at = r.values[5];
            out.push_back(d);
        }
    }
    return out;
}

std::optional<DepartmentRecord> DepartmentRepo::findById(int64_t id) {
    std::string sql = "SELECT id,parent_id,name,description,created_by,created_at FROM departments WHERE id=" +
                      std::to_string(id) + " LIMIT 1";
    std::vector<db::Row> rows;
    if (!conn_.query(sql, rows) || rows.empty()) return std::nullopt;
    DepartmentRecord d;
    d.id = rows[0].values[0].empty() ? 0 : std::stoll(rows[0].values[0]);
    d.parent_id = rows[0].values[1].empty() ? 0 : std::stoll(rows[0].values[1]);
    d.name = rows[0].values[2];
    d.description = rows[0].values[3];
    d.created_by = rows[0].values[4].empty() ? 0 : std::stoll(rows[0].values[4]);
    d.created_at = rows[0].values[5];
    return d;
}

int64_t DepartmentRepo::create(const std::string& name, const std::string& description, int64_t parentId, int64_t createdBy) {
    std::string sql = "INSERT INTO departments (parent_id,name,description,created_by) VALUES (" +
                      std::to_string(parentId) + ",'" +
                      db::escape(conn_.raw(), name) + "','" +
                      db::escape(conn_.raw(), description) + "'," +
                      std::to_string(createdBy) + ")";
    if (conn_.exec(sql) < 0) return -1;
    return std::stoll(conn_.lastInsertId());
}

bool DepartmentRepo::update(int64_t id, const std::string& name, const std::string& description, int64_t parentId) {
    std::string sql = "UPDATE departments SET parent_id=" + std::to_string(parentId) +
                      ", name='" + db::escape(conn_.raw(), name) +
                      "', description='" + db::escape(conn_.raw(), description) +
                      "' WHERE id=" + std::to_string(id);
    return conn_.exec(sql) >= 0;
}

bool DepartmentRepo::remove(int64_t id) {
    return conn_.exec("DELETE FROM departments WHERE id=" + std::to_string(id)) >= 0;
}

std::vector<DeptManager> DepartmentRepo::managers(int64_t deptId) {
    std::vector<DeptManager> out;
    std::string sql =
        "SELECT dm.user_id,u.account,u.display_name,dm.mgr_level "
        "FROM department_managers dm JOIN users u ON u.id=dm.user_id "
        "WHERE dm.dept_id=" + std::to_string(deptId) + " ORDER BY dm.mgr_level";
    std::vector<db::Row> rows;
    if (!conn_.query(sql, rows)) return out;
    for (auto& r : rows) {
        DeptManager m;
        m.user_id = std::stoll(r.values[0]);
        m.account = r.values[1];
        m.display_name = r.values[2];
        m.mgr_level = std::stoi(r.values[3]);
        out.push_back(m);
    }
    return out;
}

// 覆盖式设置某一档管理员：先清除同档旧记录，再插入新档
bool DepartmentRepo::setManager(int64_t deptId, int64_t userId, int mgrLevel) {
    std::string sql = "DELETE FROM department_managers WHERE dept_id=" +
                      std::to_string(deptId) + " AND mgr_level=" + std::to_string(mgrLevel);
    conn_.exec(sql);
    if (userId <= 0) return true;  // 仅清除该档（置空）
    sql = "INSERT INTO department_managers (dept_id,user_id,mgr_level) VALUES (" +
          std::to_string(deptId) + "," + std::to_string(userId) + "," +
          std::to_string(mgrLevel) + ")";
    return conn_.exec(sql) >= 0;
}

bool DepartmentRepo::removeManager(int64_t deptId, int64_t userId) {
    std::string sql = "DELETE FROM department_managers WHERE dept_id=" +
                      std::to_string(deptId) + " AND user_id=" + std::to_string(userId);
    return conn_.exec(sql) >= 0;
}

bool DepartmentRepo::addMember(int64_t deptId, int64_t userId) {
    std::string sql = "INSERT IGNORE INTO department_members (dept_id,user_id) VALUES (" +
                      std::to_string(deptId) + "," + std::to_string(userId) + ")";
    return conn_.exec(sql) >= 0;
}

bool DepartmentRepo::removeMember(int64_t deptId, int64_t userId) {
    std::string sql = "DELETE FROM department_members WHERE dept_id=" +
                      std::to_string(deptId) + " AND user_id=" + std::to_string(userId);
    return conn_.exec(sql) >= 0;
}

std::vector<int64_t> DepartmentRepo::memberIds(int64_t deptId) {
    std::vector<int64_t> out;
    std::string sql = "SELECT user_id FROM department_members WHERE dept_id=" +
                      std::to_string(deptId);
    std::vector<db::Row> rows;
    if (!conn_.query(sql, rows)) return out;
    for (auto& r : rows) out.push_back(std::stoll(r.values[0]));
    return out;
}

bool DepartmentRepo::isMember(int64_t deptId, int64_t userId) {
    std::vector<db::Row> rows;
    std::string sql = "SELECT COUNT(*) FROM department_members WHERE dept_id=" +
                      std::to_string(deptId) + " AND user_id=" + std::to_string(userId);
    if (!conn_.query(sql, rows) || rows.empty()) return false;
    return rows[0].values[0] != "0";
}

int64_t DepartmentRepo::memberCount(int64_t deptId) {
    std::vector<db::Row> rows;
    std::string sql = "SELECT COUNT(*) FROM department_members WHERE dept_id=" +
                      std::to_string(deptId);
    if (!conn_.query(sql, rows) || rows.empty()) return 0;
    return std::stoll(rows[0].values[0]);
}

}  // namespace evwang