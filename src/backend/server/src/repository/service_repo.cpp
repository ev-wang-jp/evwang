#include "repository/service_repo.h"

#include "db/db_util.h"

namespace evwang {

static const char* kSel =
    "SELECT s.id,s.name,s.description,s.file_name,s.file_key,s.exec_cmd,"
    "s.uploader_id,s.approver_id,s.status,s.run_pid,s.created_at,s.approved_at,"
    "usr.account,apr.account "
    "FROM system_services s "
    "LEFT JOIN users usr ON usr.id=s.uploader_id "
    "LEFT JOIN users apr ON apr.id=s.approver_id ";

int64_t ServiceRepo::create(const ServiceRecord& s) {
    std::string sql =
        "INSERT INTO system_services "
        "(name,description,file_name,file_key,exec_cmd,uploader_id,status) VALUES ('" +
        db::escape(conn_.raw(), s.name) + "','" +
        db::escape(conn_.raw(), s.description) + "','" +
        db::escape(conn_.raw(), s.file_name) + "','" +
        db::escape(conn_.raw(), s.file_key) + "','" +
        db::escape(conn_.raw(), s.exec_cmd) + "'," +
        std::to_string(s.uploader_id) + ",'" +
        db::escape(conn_.raw(), s.status) + "')";
    if (conn_.exec(sql) < 0) return -1;
    return (int64_t)std::stoll(conn_.lastInsertId());
}

static ServiceRecord rowToService(const db::Row& r) {
    ServiceRecord s;
    if (r.values.size() >= 14) {
        s.id = r.values[0].empty() ? 0 : std::stoll(r.values[0]);
        s.name = r.values[1];
        s.description = r.values[2];
        s.file_name = r.values[3];
        s.file_key = r.values[4];
        s.exec_cmd = r.values[5];
        s.uploader_id = r.values[6].empty() ? 0 : std::stoll(r.values[6]);
        s.approver_id = r.values[7].empty() ? 0 : std::stoll(r.values[7]);
        s.status = r.values[8];
        s.run_pid = r.values[9].empty() ? 0 : std::stoi(r.values[9]);
        s.created_at = r.values[10];
        s.approved_at = r.values[11];
        s.uploader_account = r.values[12];
        s.approver_account = r.values[13];
    }
    return s;
}

std::optional<ServiceRecord> ServiceRepo::findById(int64_t id) {
    std::vector<db::Row> rows;
    if (!conn_.query(std::string(kSel) + "WHERE s.id=" + std::to_string(id) + " LIMIT 1", rows) ||
        rows.empty())
        return std::nullopt;
    return rowToService(rows[0]);
}

std::optional<ServiceRecord> ServiceRepo::findByName(const std::string& name) {
    std::vector<db::Row> rows;
    if (!conn_.query(std::string(kSel) + "WHERE s.name='" + db::escape(conn_.raw(), name) + "' LIMIT 1", rows) ||
        rows.empty())
        return std::nullopt;
    return rowToService(rows[0]);
}

std::vector<ServiceRecord> ServiceRepo::listAll() {
    std::vector<ServiceRecord> out;
    std::vector<db::Row> rows;
    if (!conn_.query(std::string(kSel) + "ORDER BY s.id DESC", rows)) return out;
    for (auto& r : rows) out.push_back(rowToService(r));
    return out;
}

bool ServiceRepo::updateStatus(int64_t id, const std::string& status, int32_t runPid) {
    std::string sql = "UPDATE system_services SET status='" +
                      db::escape(conn_.raw(), status) + "', run_pid=" + std::to_string(runPid) +
                      " WHERE id=" + std::to_string(id);
    return conn_.exec(sql) >= 0;
}

bool ServiceRepo::approve(int64_t id, int64_t approverId) {
    std::string sql =
        "UPDATE system_services SET status='approved', run_pid=0, approver_id=" +
        std::to_string(approverId) +
        ", approved_at=NOW(3) WHERE id=" + std::to_string(id);
    return conn_.exec(sql) >= 0;
}

bool ServiceRepo::reject(int64_t id, int64_t approverId) {
    std::string sql = "UPDATE system_services SET status='rejected', run_pid=0, approver_id=" +
                      std::to_string(approverId) + " WHERE id=" + std::to_string(id);
    return conn_.exec(sql) >= 0;
}

bool ServiceRepo::remove(int64_t id) {
    return conn_.exec("DELETE FROM system_services WHERE id=" + std::to_string(id)) >= 0;
}

bool ServiceRepo::clearRunPid(int64_t id) {
    return conn_.exec("UPDATE system_services SET run_pid=0 WHERE id=" + std::to_string(id)) >= 0;
}

}  // namespace evwang