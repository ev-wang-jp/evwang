#ifndef EVWANG_MAIL_SERVICE_H
#define EVWANG_MAIL_SERVICE_H

#include <optional>
#include <string>

#include "config/config.h"
#include "db/engine_conn.h"

namespace evwang {

struct MailMessage {
    int64_t id = 0;
    std::string from_user;      // 内部账号
    std::string to_user;        // 收件账号（内部）
    std::string subject;
    std::string body;
    std::string state;          // inbox | sent | draft
    int64_t folder = 0;         // 0=inbox 1=sent 2=trash 3=draft
    int is_read = 0;
    std::string created_at;
};

// 自建内部邮局（路线 A）：SMTP 收/发，所有报文落库；前端直接读库 API
class MailService {
public:
    MailService(const Config& cfg, db::Conn& conn);

    int64_t sendInternal(int64_t fromUserId, const std::string& toAccount,
                         const std::string& subject, const std::string& body,
                         std::string& err);
    int64_t saveDraft(int64_t fromUserId, const std::string& toAccount,
                      const std::string& subject, const std::string& body,
                      std::string& err);
    // 投递到收件箱（本地 SMTP 收件路径）
    bool deliverToInbox(const std::string& toAccount, const MailMessage& m);
    std::vector<MailMessage> list(int64_t userId, const std::string& folder);
    std::optional<MailMessage> findById(int64_t id);
    bool markRead(int64_t id);
    bool softDelete(int64_t id);
    // 注册/开通账号时自动创建邮箱（区住：账号即邮箱名）
    bool provisionMailbox(const std::string& account);
    bool mailboxExists(const std::string& account);

private:
    const Config& cfg_;
    db::Conn& conn_;
};

}  // namespace evwang

#endif  // EVWANG_MAIL_SERVICE_H