#include "service/mail_service.h"

#include "db/db_util.h"
#include "repository/user_repo.h"
#include "util/log.h"

namespace evwang {

MailService::MailService(const Config& cfg, db::Conn& conn) : cfg_(cfg), conn_(conn) {}

bool MailService::mailboxExists(const std::string& account) {
    std::vector<db::Row> rows;
    std::string sql = "SELECT 1 FROM users WHERE account='" +
                      db::escape(conn_.raw(), account) + "' LIMIT 1";
    if (!conn_.query(sql, rows)) return false;
    return !rows.empty();
}

bool MailService::provisionMailbox(const std::string& account) {
    // 内部账号即邮箱信箱名；账号存在即视为已开通
    return mailboxExists(account);
}

int64_t MailService::sendInternal(int64_t fromUserId, const std::string& toAccount,
                                  const std::string& subject, const std::string& body,
                                  std::string& err) {
    if (!mailboxExists(toAccount)) { err = "recipient account does not exist"; return -1; }
    // 写 sent（from 视角）
    std::string sql =
        "INSERT INTO mails (from_user,to_user,subject,body,folder,state,is_read) VALUES ("
        " (SELECT account FROM users WHERE id=" + std::to_string(fromUserId) + "),'" +
        db::escape(conn_.raw(), toAccount) + "','" + db::escape(conn_.raw(), subject) + "','" +
        db::escape(conn_.raw(), body) + "',1,'sent',0)";
    if (conn_.exec(sql) < 0) { err = "db error"; return -1; }
    int64_t sentId = std::stoll(conn_.lastInsertId());
    // 写收件人 inbox
    std::string inbox =
        "INSERT INTO mails (from_user,to_user,subject,body,folder,state,is_read) VALUES ("
        " (SELECT account FROM users WHERE id=" + std::to_string(fromUserId) + "),'" +
        db::escape(conn_.raw(), toAccount) + "','" + db::escape(conn_.raw(), subject) + "','" +
        db::escape(conn_.raw(), body) + "',0,'inbox',0)";
    conn_.exec(inbox);
    log::info("mail sent from " + std::to_string(fromUserId) + " to " + toAccount);
    return sentId;
}

int64_t MailService::saveDraft(int64_t fromUserId, const std::string& toAccount,
                               const std::string& subject, const std::string& body,
                               std::string& err) {
    std::string sql =
        "INSERT INTO mails (from_user,to_user,subject,body,folder,state,is_read) VALUES ("
        " (SELECT account FROM users WHERE id=" + std::to_string(fromUserId) + "),'" +
        db::escape(conn_.raw(), toAccount) + "','" + db::escape(conn_.raw(), subject) + "','" +
        db::escape(conn_.raw(), body) + "',3,'draft',0)";
    if (conn_.exec(sql) < 0) { err = "db error"; return -1; }
    return std::stoll(conn_.lastInsertId());
}

bool MailService::deliverToInbox(const std::string& toAccount, const MailMessage& m) {
    std::string sql =
        "INSERT INTO mails (from_user,to_user,subject,body,folder,state,is_read) VALUES ('" +
        db::escape(conn_.raw(), m.from_user) + "','" + db::escape(conn_.raw(), toAccount) +
        "','" + db::escape(conn_.raw(), m.subject) + "','" +
        db::escape(conn_.raw(), m.body) + "',0,'inbox',0)";
    return conn_.exec(sql) >= 0;
}

std::vector<MailMessage> MailService::list(int64_t userId, const std::string& folder) {
    std::vector<MailMessage> out;
    std::vector<db::Row> rows;
    // 用 account 关联 mails.to_user（收件箱）或 from_user（发件箱）
    std::string acc;
    { std::string s = "SELECT account FROM users WHERE id=" + std::to_string(userId) + " LIMIT 1";
      if (!conn_.query(s, rows) || rows.empty()) return out;
      acc = rows[0].values[0]; rows.clear(); }
    std::string where;
    if (folder == "sent")
        where = "from_user='" + db::escape(conn_.raw(), acc) + "' AND folder=1";
    else if (folder == "draft")
        where = "from_user='" + db::escape(conn_.raw(), acc) + "' AND folder=3";
    else
        where = "to_user='" + db::escape(conn_.raw(), acc) + "' AND folder=0";
    std::string sql = "SELECT id,from_user,to_user,subject,body,state,is_read,created_at "
                      "FROM mails WHERE " + where + " ORDER BY id DESC LIMIT 500";
    rows.clear();
    if (!conn_.query(sql, rows)) return out;
    for (auto& r : rows) {
        MailMessage m;
        auto n = [](const std::string& s, long long d) { try { return std::stoll(s); } catch (...) { return d; } };
        auto b = [](const std::string& s, int d) { try { return std::stoi(s); } catch (...) { return d; } };
        auto safe = [&](size_t i, const std::string& d) { return i < r.values.size() ? r.values[i] : d; };
        m.id = n(safe(0, "0"), 0);
        m.from_user = safe(1, "");
        m.to_user = safe(2, "");
        m.subject = safe(3, "");
        m.body = safe(4, "");
        m.state = safe(5, "");
        m.is_read = b(safe(6, "0"), 0);
        m.created_at = safe(7, "");
        out.push_back(std::move(m));
    }
    return out;
}

std::optional<MailMessage> MailService::findById(int64_t id) {
    std::vector<db::Row> rows;
    std::string sql = "SELECT id,from_user,to_user,subject,body,state,folder,is_read,created_at "
                      "FROM mails WHERE id=" + std::to_string(id) + " LIMIT 1";
    if (!conn_.query(sql, rows) || rows.empty()) return std::nullopt;
    auto& r = rows[0];
    MailMessage m;
    auto n = [](const std::string& s, long long d) { try { return std::stoll(s); } catch (...) { return d; } };
    auto b = [](const std::string& s, int d) { try { return std::stoi(s); } catch (...) { return d; } };
    auto safe = [&](size_t i, const std::string& d) { return i < r.values.size() ? r.values[i] : d; };
    m.id = n(safe(0, "0"), 0);
    m.from_user = safe(1, "");
    m.to_user = safe(2, "");
    m.subject = safe(3, "");
    m.body = safe(4, "");
    m.state = safe(5, "");
    m.folder = b(safe(6, "0"), 0);
    m.is_read = b(safe(7, "0"), 0);
    m.created_at = safe(8, "");
    return m;
}

bool MailService::markRead(int64_t id) {
    return conn_.exec("UPDATE mails SET is_read=1 WHERE id=" + std::to_string(id)) >= 0;
}

bool MailService::softDelete(int64_t id) {
    return conn_.exec("UPDATE mails SET folder=2 WHERE id=" + std::to_string(id)) >= 0;
}

}  // namespace evwang