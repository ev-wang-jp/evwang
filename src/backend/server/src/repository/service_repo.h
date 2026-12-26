#ifndef EVWANG_SERVICE_REPO_H
#define EVWANG_SERVICE_REPO_H

#include <optional>
#include <string>
#include <vector>

#include "db/engine_conn.h"

namespace evwang {

struct ServiceRecord {
    int64_t id = 0;
    std::string name;
    std::string description;
    std::string file_name;
    std::string file_key;
    std::string exec_cmd;
    int64_t uploader_id = 0;
    int64_t approver_id = 0;
    std::string status;      // pending/approved/rejected/running/stopped/error
    int32_t  run_pid = 0;
    std::string created_at;
    std::string approved_at;
    // 联表附加
    std::string uploader_account;
    std::string approver_account;
};

class ServiceRepo {
public:
    explicit ServiceRepo(db::Conn& conn) : conn_(conn) {}

    int64_t create(const ServiceRecord& s);
    std::optional<ServiceRecord> findById(int64_t id);
    std::optional<ServiceRecord> findByName(const std::string& name);
    std::vector<ServiceRecord> listAll();
    bool updateStatus(int64_t id, const std::string& status, int32_t runPid);
    bool approve(int64_t id, int64_t approverId);
    bool reject(int64_t id, int64_t approverId);
    bool remove(int64_t id);
    bool clearRunPid(int64_t id);

    db::Conn& conn() { return conn_; }
    const std::string& err() const { return conn_.err(); }

    // 状态常量
    static std::string StPending() { return "pending"; }
    static std::string StApproved() { return "approved"; }
    static std::string StRejected() { return "rejected"; }
    static std::string StRunning() { return "running"; }
    static std::string StStopped() { return "stopped"; }
    static std::string StError() { return "error"; }

private:
    db::Conn& conn_;
};

}  // namespace evwang

#endif  // EVWANG_SERVICE_REPO_H