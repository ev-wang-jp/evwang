#ifndef EVWANG_USER_REPO_H
#define EVWANG_USER_REPO_H

#include <optional>
#include <string>

#include "db/engine_conn.h"

namespace evwang {

struct UserRecord {
    int64_t id = 0;
    std::string account;
    std::string display_name;
    std::string password_hash;
    std::string email;
    std::string phone;
    std::string global_role;
    std::string affiliation;
    int main_level = 2;    // 职级主级 0=外部 1~6
    int sub_rank = 1;      // 档内次档 1~3
    int64_t points = 0;    // 点数
    int64_t appointed_by = 0;
    std::string status;
    std::string created_at;
    std::string updated_at;
    std::string avatar;
};

class UserRepo {
public:
    explicit UserRepo(db::Conn& conn) : conn_(conn) {}

    // 按账号查找；不存在返回 nullopt
    std::optional<UserRecord> findByAccount(const std::string& account);
    std::optional<UserRecord> findById(int64_t id);
    // 按手机号查找；不存在返回 nullopt（短信验证码登录用）
    std::optional<UserRecord> findByPhone(const std::string& phone);
    // 按显示名查找；不存在返回 nullopt（保证名字系统内唯一）
    std::optional<UserRecord> findByDisplay(const std::string& display_name);
    // 创建用户；返回新 id，失败返回 -1
    int64_t create(const UserRecord& u);
    // 更新用户字段（不改密码哈希时传空串表不更新密码）
    bool update(int64_t id, const std::string& display_name,
                const std::string& phone, const std::string& global_role,
                const std::string& affiliation, int main_level, int sub_rank,
                int64_t appointed_by, const std::string& status);
    bool setPassword(int64_t id, const std::string& hash);
    // 自助资料维护：修改显示名/手机号（account 保留不变）
    bool updateProfile(int64_t id, const std::string& display_name,
                       const std::string& phone);
    bool setStatus(int64_t id, const std::string& status);
    // 更新头像文件名（空串表示清除头像）
    bool setAvatar(int64_t id, const std::string& filename);
    // 给用户增加/扣减点数（delta 可为负），用于充值到账
    bool addPoints(int64_t id, int64_t delta);
    const std::string& err() const { return conn_.err(); }

private:
    db::Conn& conn_;
};

// 登录失败计数
class LoginAttemptRepo {
public:
    explicit LoginAttemptRepo(db::Conn& conn) : conn_(conn) {}
    bool reset(int64_t userId);
    // 返回（当前失败次数, 是否处于锁定窗口内）
    std::pair<int, bool> state(int64_t userId);
    bool recordFailure(int64_t userId, int maxFail, int lockMinutes);
    bool isLocked(int64_t userId);
    const std::string& err() const { return conn_.err(); }

private:
    db::Conn& conn_;
};

}  // namespace evwang

#endif  // EVWANG_USER_REPO_H