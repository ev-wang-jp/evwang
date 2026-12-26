#ifndef EVWANG_DEPARTMENT_REPO_H
#define EVWANG_DEPARTMENT_REPO_H

#include <string>
#include <vector>
#include <optional>

#include "db/engine_conn.h"

namespace evwang {

struct DepartmentRecord {
    int64_t id = 0;
    int64_t parent_id = 0;
    std::string name;
    std::string description;
    int64_t created_by = 0;
    std::string created_at;
};

struct DeptManager {
    int64_t user_id = 0;
    std::string account;
    std::string display_name;
    int mgr_level = 1;   // 1=大 2=中 3=小（超管 1~3 档）
};

// 部门仓库：6 级超管创建部门，指派多级管理员（大/中/小）
class DepartmentRepo {
public:
    explicit DepartmentRepo(db::Conn& conn) : conn_(conn) {}

    std::vector<DepartmentRecord> listAll();
    std::optional<DepartmentRecord> findById(int64_t id);
    int64_t create(const std::string& name, const std::string& description, int64_t parentId, int64_t createdBy);
    bool update(int64_t id, const std::string& name, const std::string& description, int64_t parentId);
    bool remove(int64_t id);
    // 部门管理员
    std::vector<DeptManager> managers(int64_t deptId);
    bool setManager(int64_t deptId, int64_t userId, int mgrLevel);   // 覆盖式设置某档
    bool removeManager(int64_t deptId, int64_t userId);
    // 部门成员
    bool addMember(int64_t deptId, int64_t userId);
    bool removeMember(int64_t deptId, int64_t userId);
    std::vector<int64_t> memberIds(int64_t deptId);
    bool isMember(int64_t deptId, int64_t userId);
    int64_t memberCount(int64_t deptId);

    db::Conn& conn() { return conn_; }
    const std::string& err() const { return conn_.err(); }

private:
    db::Conn& conn_;
};

}  // namespace evwang

#endif  // EVWANG_DEPARTMENT_REPO_H