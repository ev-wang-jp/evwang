#include "repository/token_repo.h"

#include "db/db_util.h"
#include "util/time.h"

namespace evwang {

static std::string hexize(const std::string& raw) {
    // 调用方传入的 hash 已是 hex 字符串，这里原样返回
    return raw;
}

bool TokenRepo::saveRefresh(int64_t userId, const std::string& hash,
                            const std::string& expiresAt) {
    std::string sql =
        "INSERT INTO refresh_tokens (user_id,token_hash,expires_at) VALUES (" +
        std::to_string(userId) + ",'" + db::escape(conn_.raw(), hexize(hash)) +
        "','" + expiresAt + "')";
    return conn_.exec(sql) >= 0;
}

bool TokenRepo::consumeRefresh(int64_t userId, const std::string& hash,
                               int64_t nowSec) {
    std::string expires = time_util::addSecondsUtc(0);
    std::string sql =
        "UPDATE refresh_tokens SET revoked=1 WHERE user_id=" +
        std::to_string(userId) + " AND token_hash='" +
        db::escape(conn_.raw(), hexize(hash)) +
        "' AND revoked=0 AND expires_at>'" + expires + "'";
    int64_t n = conn_.exec(sql);
    return n > 0;
}

bool TokenRepo::revokeAll(int64_t userId) {
    std::string sql = "UPDATE refresh_tokens SET revoked=1 WHERE user_id=" +
                      std::to_string(userId) + " AND revoked=0";
    return conn_.exec(sql) >= 0;
}

bool TokenRepo::saveAccess(int64_t userId, const std::string& hash,
                           const std::string& expiresAt) {
    std::string sql =
        "INSERT INTO access_tokens (user_id,token_hash,expires_at) VALUES (" +
        std::to_string(userId) + ",'" + db::escape(conn_.raw(), hexize(hash)) +
        "','" + expiresAt + "')";
    return conn_.exec(sql) >= 0;
}

}  // namespace evwang