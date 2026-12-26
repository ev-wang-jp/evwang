#ifndef EVWANG_TOKEN_REPO_H
#define EVWANG_TOKEN_REPO_H

#include <cstdint>
#include <string>

#include "db/engine_conn.h"

namespace evwang {

// refresh token 及 access token 存储（只存哈希）
class TokenRepo {
public:
    explicit TokenRepo(db::Conn& conn) : conn_(conn) {}

    // 保存 refresh token（哈希 + 过期）
    bool saveRefresh(int64_t userId, const std::string& hash,
                     const std::string& expiresAt);
    // 校验 refresh token：存在、未撤销、未过期
    bool consumeRefresh(int64_t userId, const std::string& hash,
                        int64_t nowSec);
    // 作废某用户全部 refresh token
    bool revokeAll(int64_t userId);
    // 保存 access token
    bool saveAccess(int64_t userId, const std::string& hash,
                    const std::string& expiresAt);
    const std::string& err() const { return conn_.err(); }

private:
    db::Conn& conn_;
};

}  // namespace evwang

#endif  // EVWANG_TOKEN_REPO_H