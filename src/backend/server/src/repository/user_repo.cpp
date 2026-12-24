#include "repository/user_repo.h"

#include "db/db_util.h"
#include "util/string.h"
#include "util/time.h"

namespace evwang {

static UserRecord rowToUser(const db::Row& r) {
    UserRecord u;
    if (r.values.size() >= 15) {
        u.id = std::stoll(r.values[0]);
        u.account = r.values[1];
        u.display_name = r.values[2];
        u.password_hash = r.values[3];
        u.email = r.values[4];
        u.phone = r.values[5];
        u.global_role = r.values[6];
        u.affiliation = r.values[7];
        u.main_level = std::atoi(r.values[8].c_str());
        u.sub_rank = std::atoi(r.values[9].c_str());
        u.points = r.values[10].empty() ? 0 : std::stoll(r.values[10]);
        u.appointed_by = r.values[11].empty() ? 0 : std::stoll(r.values[11]);
        u.status = r.values[12];
        u.created_at = r.values[13];
        u.updated_at = r.values[14];
        u.avatar = r.values.size() > 15 ? r.values[15] : "";
    }
    return u;
}

std::optional<UserRecord> UserRepo::findByAccount(const std::string& account) {
    std::vector<db::Row> rows;
    std::string sql =
        "SELECT id,account,display_name,password_hash,email,phone,"
        "global_role,affiliation,main_level,sub_rank,points,appointed_by,status,created_at,updated_at,avatar FROM users "
        "WHERE account='" + db::escape(conn_.raw(), account) + "' LIMIT 1";
    if (!conn_.query(sql, rows) || rows.empty()) return std::nullopt;
    return rowToUser(rows[0]);
}

std::optional<UserRecord> UserRepo::findById(int64_t id) {
    std::vector<db::Row> rows;
    std::string sql =
        "SELECT id,account,display_name,password_hash,email,phone,"
        "global_role,affiliation,main_level,sub_rank,points,appointed_by,status,created_at,updated_at,avatar FROM users "
        "WHERE id=" + std::to_string(id) + " LIMIT 1";
    if (!conn_.query(sql, rows) || rows.empty()) return std::nullopt;
    return rowToUser(rows[0]);
}

std::optional<UserRecord> UserRepo::findByPhone(const std::string& phone) {
    std::vector<db::Row> rows;
    std::string sql =
        "SELECT id,account,display_name,password_hash,email,phone,"
        "global_role,affiliation,main_level,sub_rank,points,appointed_by,status,created_at,updated_at,avatar FROM users "
        "WHERE phone='" + db::escape(conn_.raw(), phone) + "' LIMIT 1";
    if (!conn_.query(sql, rows) || rows.empty()) return std::nullopt;
    return rowToUser(rows[0]);
}

std::optional<UserRecord> UserRepo::findByDisplay(const std::string& display_name) {
    std::vector<db::Row> rows;
    std::string sql =
        "SELECT id,account,display_name,password_hash,email,phone,"
        "global_role,affiliation,main_level,sub_rank,points,appointed_by,status,created_at,updated_at,avatar FROM users "
        "WHERE display_name='" + db::escape(conn_.raw(), display_name) + "' LIMIT 1";
    if (!conn_.query(sql, rows) || rows.empty()) return std::nullopt;
    return rowToUser(rows[0]);
}

int64_t UserRepo::create(const UserRecord& u) {
    std::string sql =
        "INSERT INTO users (account,display_name,password_hash,email,phone,"
        "global_role,affiliation,main_level,sub_rank,appointed_by,status) VALUES ('" +
        db::escape(conn_.raw(), u.account) + "','" +
        db::escape(conn_.raw(), u.display_name) + "','" +
        db::escape(conn_.raw(), u.password_hash) + "','" +
        db::escape(conn_.raw(), u.email) + "','" +
        db::escape(conn_.raw(), u.phone) + "','" +
        db::escape(conn_.raw(), u.global_role) + "','" +
        db::escape(conn_.raw(), u.affiliation) + "'," +
        std::to_string(u.main_level) + "," +
        std::to_string(u.sub_rank) + "," +
        std::to_string(u.appointed_by) + ",'" +
        db::escape(conn_.raw(), u.status) + "')";
    if (conn_.exec(sql) < 0) return -1;
    return (int64_t)std::stoll(conn_.lastInsertId());
}

bool UserRepo::update(int64_t id, const std::string& display_name,
                      const std::string& phone,
                      const std::string& global_role,
                      const std::string& affiliation, int main_level,
                      int sub_rank, int64_t appointed_by,
                      const std::string& status) {
    std::string parts;
    if (!display_name.empty())
        parts += "display_name='" + db::escape(conn_.raw(), display_name) + "',";
    if (!phone.empty())
        parts += "phone='" + db::escape(conn_.raw(), phone) + "',";
    if (!global_role.empty())
        parts += "global_role='" + db::escape(conn_.raw(), global_role) + "',";
    if (!affiliation.empty())
        parts += "affiliation='" + db::escape(conn_.raw(), affiliation) + "',";
    parts += "main_level=" + std::to_string(main_level) + ",";
    parts += "sub_rank=" + std::to_string(sub_rank) + ",";
    if (appointed_by > 0)
        parts += "appointed_by=" + std::to_string(appointed_by) + ",";
    if (!status.empty())
        parts += "status='" + db::escape(conn_.raw(), status) + "',";
    if (parts.empty()) return true;
    parts.pop_back();
    std::string sql = "UPDATE users SET " + parts + " WHERE id=" + std::to_string(id);
    return conn_.exec(sql) >= 0;
}

bool UserRepo::setPassword(int64_t id, const std::string& hash) {
    std::string sql = "UPDATE users SET password_hash='" +
                      db::escape(conn_.raw(), hash) + "' WHERE id=" +
                      std::to_string(id);
    return conn_.exec(sql) >= 0;
}

bool UserRepo::updateProfile(int64_t id, const std::string& display_name,
                             const std::string& phone) {
    std::string sql = "UPDATE users SET display_name='" +
                      db::escape(conn_.raw(), display_name) + "',phone='" +
                      db::escape(conn_.raw(), phone) + "' WHERE id=" +
                      std::to_string(id);
    return conn_.exec(sql) >= 0;
}

bool UserRepo::setStatus(int64_t id, const std::string& status) {
    std::string sql = "UPDATE users SET status='" +
                      db::escape(conn_.raw(), status) + "' WHERE id=" +
                      std::to_string(id);
    return conn_.exec(sql) >= 0;
}

bool UserRepo::setAvatar(int64_t id, const std::string& filename) {
    std::string sql = "UPDATE users SET avatar='" +
                      db::escape(conn_.raw(), filename) + "' WHERE id=" +
                      std::to_string(id);
    return conn_.exec(sql) >= 0;
}

bool UserRepo::addPoints(int64_t id, int64_t delta) {
    std::string sql =
        "UPDATE users SET points = points + (" + std::to_string(delta) +
        ") WHERE id=" + std::to_string(id);
    // 受影响行数必须 > 0：若 users 表缺 points 列或 id 不匹配，exec 返回 0，
    // 此时应视为加点失败而非误报成功（否则前端提示成功但点数不变）。
    return conn_.exec(sql) > 0;
}

// ---------- LoginAttemptRepo ----------
bool LoginAttemptRepo::reset(int64_t userId) {
    std::string sql =
        "INSERT INTO login_attempts (user_id,fail_count,locked_until) VALUES (" +
        std::to_string(userId) + ",0,NULL) "
        "ON DUPLICATE KEY UPDATE fail_count=0,locked_until=NULL";
    return conn_.exec(sql) >= 0;
}

std::pair<int, bool> LoginAttemptRepo::state(int64_t userId) {
    std::vector<db::Row> rows;
    std::string sql = "SELECT fail_count,locked_until FROM login_attempts "
                      "WHERE user_id=" + std::to_string(userId) + " LIMIT 1";
    if (!conn_.query(sql, rows) || rows.empty()) return {0, false};
    int fail = std::atoi(rows[0].values[0].c_str());
    bool locked = false;
    if (!rows[0].values[1].empty()) {
        int64_t lu = time_util::parseUtc(rows[0].values[1]);
        locked = lu > time_util::nowSec();
    }
    return {fail, locked};
}

bool LoginAttemptRepo::recordFailure(int64_t userId, int maxFail, int lockMinutes) {
    auto [fail, locked] = state(userId);
    int newFail = fail + 1;
    std::string lockedExpr = "NULL";
    if (newFail >= maxFail) {
        lockedExpr = "'" + time_util::addSecondsUtc((int64_t)lockMinutes * 60) + "'";
    }
    std::string sql =
        "INSERT INTO login_attempts (user_id,fail_count,locked_until) VALUES (" +
        std::to_string(userId) + "," + std::to_string(newFail) + "," +
        lockedExpr + ") "
        "ON DUPLICATE KEY UPDATE fail_count=" + std::to_string(newFail) +
        ",locked_until=" + lockedExpr;
    return conn_.exec(sql) >= 0;
}

bool LoginAttemptRepo::isLocked(int64_t userId) {
    return state(userId).second;
}

}  // namespace evwang