#include "db/engine.h"

#include <filesystem>
#include <fstream>
#include <sstream>

#include "util/log.h"

namespace evwang::db {

namespace {
char CELL_SEP = '\x1f';  // 单元格分隔（值内安全字符）
char FIELD_SEP = '\x1e'; // 结构字段分隔 / 序列内分隔

// 值转义：\x1f -> 两字节转义对，\n -> \x01，\ → \\、\x1e -> \x02
std::string encCell(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
            case '\x1f': out += "\\f"; break;
            case '\x1e': out += "\\e"; break;
            case '\n': out += "\\n"; break;
            case '\\': out += "\\\\"; break;
            default: out += c;
        }
    }
    return out;
}
std::string decCell(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            switch (s[i + 1]) {
                case 'f': out += '\x1f'; break;
                case 'e': out += '\x1e'; break;
                case 'n': out += '\n'; break;
                default: out += s[i + 1];
            }
            ++i;
        } else {
            out += s[i];
        }
    }
    return out;
}
}  // namespace

std::string Table::cell(size_t row, const std::string& col) const {
    auto it = colIndex.find(col);
    if (it == colIndex.end() || row >= rows.size()) return "";
    size_t idx = it->second;
    return idx < rows[row].size() ? rows[row][idx] : "";
}

Engine& Engine::instance() {
    static Engine e;
    return e;
}

// ---- 内置 schema：与 schema.sql 对齐。仅存列结构与唯一键，不落数据。----
void Engine::bootstrapSchema() {
    auto col = [](const std::string& n, const std::string& def, bool hasDef, bool ai) {
        ColumnDef c;
        c.name = n;
        c.default_ = def;
        c.has_default = hasDef;
        c.auto_incr = ai;
        return c;
    };
    auto mk = [this](const std::string& t, const std::vector<ColumnDef>& cols,
                     std::vector<std::vector<std::string>> uks = {}) {
        Table* ex = table(t);
        if (!ex) {
            std::vector<ColumnDef> cc = cols;
            createTable(t, cc, uks);
            return;
        }
        for (const auto& c : cols) {
            auto it = ex->colIndex.find(c.name);
            if (it == ex->colIndex.end()) {
                addColumn(t, c);
            } else {
                ColumnDef& dst = ex->cols[it->second];
                dst.auto_incr = c.auto_incr;
                dst.has_default = c.has_default;
                dst.default_ = c.default_;
                dst.not_null = c.not_null;
            }
        }
    };

    mk("users", {
        col("id","",false,true), col("account","",false,false),
        col("display_name","",false,false), col("password_hash","",false,false),
        col("email","",true,false), col("phone","",true,false),
        col("global_role","normal",true,false), col("affiliation","internal",true,false),
        col("main_level","2",true,false), col("sub_rank","1",true,false),
        col("points","0",true,false), col("appointed_by","",true,false),
        col("status","enabled",true,false),
        col("created_at","",true,false), col("updated_at","",true,false),
        col("avatar","",true,false),
    }, {{"account"}});

    mk("refresh_tokens", {
        col("id","",false,true), col("user_id","",false,false),
        col("token_hash","",false,false), col("expires_at","",false,false),
        col("revoked","0",true,false), col("created_at","",true,false),
    });

    mk("login_attempts", {
        col("user_id","",false,false), col("fail_count","0",true,false),
        col("locked_until","",true,false), col("updated_at","",true,false),
    }, {{"user_id"}});

    mk("departments", {
        col("id","",false,true), col("parent_id","0",true,false),
        col("name","",false,false),
        col("description","",true,false), col("created_by","",false,false),
        col("created_at","",true,false),
    }, {{"name"}});

    mk("department_managers", {
        col("dept_id","",false,false), col("user_id","",false,false),
        col("mgr_level","1",true,false), col("created_at","",true,false),
    }, {{"dept_id","mgr_level"}});

    mk("department_members", {
        col("dept_id","",false,false), col("user_id","",false,false),
        col("created_at","",true,false),
    }, {{"dept_id","user_id"}});

    mk("access_tokens", {
        col("id","",false,true), col("user_id","",false,false),
        col("token_hash","",false,false), col("name","",true,false),
        col("scopes","all",true,false), col("expires_at","",true,false),
        col("revoked","0",true,false), col("created_at","",true,false),
    });

    mk("audit_logs", {
        col("id","",false,true), col("actor","",true,false),
        col("action","",false,false), col("entity","",true,false),
        col("entity_id","",true,false), col("detail","",true,false),
        col("ip","",true,false), col("created_at","",true,false),
    });

    mk("mails", {
        col("id","",false,true), col("from_user","",false,false),
        col("to_user","",false,false), col("subject","",false,false),
        col("body","",true,false), col("folder","0",true,false),
        col("state","inbox",true,false), col("is_read","0",true,false),
        col("created_at","",true,false),
    });

    mk("contact_messages", {
        col("id","",false,true), col("name","",false,false),
        col("contact","",false,false), col("subject","",true,false),
        col("content","",false,false), col("status","new",true,false),
        col("created_at","",true,false),
    });

    mk("system_services", {
        col("id","",false,true), col("name","",false,false),
        col("description","",true,false), col("file_name","",false,false),
        col("file_key","",false,false), col("exec_cmd","",false,false),
        col("uploader_id","",false,false), col("approver_id","",true,false),
        col("status","pending",true,false), col("run_pid","0",true,false),
        col("created_at","",true,false), col("approved_at","",true,false),
    }, {{"name"}});

    mk("service_logs", {
        col("id","",false,true), col("service_id","",false,false),
        col("actor_id","",true,false), col("action","",false,false),
        col("detail","",true,false), col("created_at","",true,false),
    });

    mk("showcase_items", {
        col("id","",false,true), col("title","",false,false),
        col("intro","",true,false), col("detail","",true,false),
        col("sort","0",true,false), col("enabled","1",true,false),
        col("image_key","",true,false), col("image_name","",true,false),
        col("images","",true,false),
        col("attach_key","",true,false), col("attach_name","",true,false),
        col("attach_size","0",true,false), col("created_at","",true,false),
        col("updated_at","",true,false),
    });

    mk("third_services", {
        col("id","",false,true), col("name","",false,false),
        col("description","",true,false), col("sort","0",true,false),
        col("enabled","1",true,false), col("external_url","",true,false),
        col("created_at","",true,false), col("updated_at","",true,false),
    });

    mk("site_config", {
        col("k","",false,false), col("v","",true,false),
        col("updated_at","",true,false),
    }, {{"k"}});

    mk("network_sites", {
        col("id","",false,true), col("name","",false,false),
        col("type","api",true,false), col("bind","0.0.0.0",true,false),
        col("port","80",true,false), col("root_path","",true,false),
        col("spa","0",true,false), col("target","",true,false),
        col("enabled","1",true,false), col("created_at","",true,false),
        col("updated_at","",true,false),
    }, {{"name"},{"bind","port"}});

    mk("firewall_ports", {
        col("id","",false,true), col("port","",false,false),
        col("name","",false,false), col("description","",true,false),
        col("enabled","0",true,false), col("created_at","",true,false),
        col("updated_at","",true,false),
    }, {{"port"}});

    mk("chat_channels", {
        col("id","",false,true), col("name","",false,false),
        col("kind","group",true,false), col("owner_id","",false,false),
        col("created_at","",true,false),
    });

    mk("chat_members", {
        col("channel_id","",false,false), col("user_id","",false,false),
        col("created_at","",true,false),
    }, {{"channel_id","user_id"}});

    mk("chat_messages", {
        col("id","",false,true), col("channel_id","",false,false),
        col("sender_id","",false,false), col("content","",false,false),
        col("created_at","",true,false),
    });

    mk("meetings", {
        col("id","",false,true), col("room_no","",false,false),
        col("name","",true,false), col("host_id","",false,false),
        col("status","open",true,false), col("created_at","",true,false),
    }, {{"room_no"}});

    mk("meeting_members", {
        col("meeting_id","",false,false), col("user_id","",false,false),
        col("created_at","",true,false),
    }, {{"meeting_id","user_id"}});

    mk("squads", {
        col("id","",false,true), col("code","",false,false),
        col("title","",false,false), col("description","",true,false),
        col("host_id","",false,false), col("status","open",true,false),
        col("created_at","",true,false),
    }, {{"code"}});

    mk("squad_members", {
        col("squad_id","",false,false), col("user_id","",false,false),
        col("created_at","",true,false),
    }, {{"squad_id","user_id"}});

}

bool Engine::open(const std::string& dataDir) {
    if (open_) return true;
    dir_ = dataDir;
    std::error_code ec;
    std::filesystem::create_directories(dir_, ec);
    loadFromDisk();
    bootstrapSchema();
    repairAutoIds();
    open_ = true;
    persistAll();
    return true;
}

void Engine::repairAutoIds() {
    for (auto& kv : tables_) {
        Table* t = kv.second.get();
        int autoIdx = -1;
        for (size_t i = 0; i < t->cols.size(); ++i)
            if (t->cols[i].auto_incr) { autoIdx = (int)i; break; }
        if (autoIdx < 0) continue;
        int64_t maxId = 0;
        for (auto& row : t->rows) {
            if (autoIdx >= (int)row.size() || row[autoIdx].empty()) continue;
            try {
                int64_t v = std::stoll(row[autoIdx]);
                if (v > maxId) maxId = v;
            } catch (...) {}
        }
        if (maxId >= t->next_id) t->next_id = maxId + 1;
        for (auto& row : t->rows) {
            while (autoIdx >= (int)row.size()) row.push_back("");
            if (row[autoIdx].empty()) row[autoIdx] = std::to_string(t->next_id++);
        }
    }
}

bool Engine::hasTable(const std::string& name) const {
    auto it = tables_.find(name);
    return it != tables_.end();
}

Table* Engine::table(const std::string& name) {
    auto it = tables_.find(name);
    if (it == tables_.end()) return nullptr;
    return it->second.get();
}

std::vector<std::string> Engine::tableNames() const {
    std::vector<std::string> names;
    for (auto& kv : tables_) names.push_back(kv.first);
    return names;
}

Table* Engine::createTable(const std::string& name, std::vector<ColumnDef>& cols,
                           std::vector<std::vector<std::string>> uniqueKeys) {
    if (hasTable(name)) return table(name);
    auto t = std::make_unique<Table>();
    t->name = name;
    t->cols = cols;
    for (size_t i = 0; i < t->cols.size(); ++i)
        t->colIndex[t->cols[i].name] = i;
    t->uniqueKeys = std::move(uniqueKeys);
    tables_[name] = std::move(t);
    return table(name);
}

bool Engine::dropTable(const std::string& name) {
    auto it = tables_.find(name);
    if (it == tables_.end()) return false;
    std::error_code ec;
    std::filesystem::path p = std::filesystem::path(dir_) / (name + ".tbl");
    std::filesystem::remove(p, ec);
    tables_.erase(it);
    return true;
}

bool Engine::addColumn(const std::string& tableName, const ColumnDef& col) {
    Table* t = table(tableName);
    if (!t || t->hasColumn(col.name)) return true;  // 已存在视为成功
    t->colIndex[col.name] = t->cols.size();
    t->cols.push_back(col);
    // 为已有行回填默认值，避免旧行缺失该列导致读取越界或空值异常（如 stoll("") 崩溃）
    std::string fill = col.has_default ? col.default_ : "";
    for (auto& row : t->rows) row.push_back(fill);
    persist(tableName);
    return true;
}

// ---- 持久化：dataDir/<table>.tbl ----
bool Engine::loadFromDisk() {
    std::error_code ec;
    bool any = false;
    for (const auto& entry : std::filesystem::directory_iterator(dir_, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        std::string fn = entry.path().filename().string();
        const std::string sfx = ".tbl";
        if (fn.size() <= sfx.size() || fn.substr(fn.size() - sfx.size()) != sfx) continue;
        std::string tname = fn.substr(0, fn.size() - sfx.size());
        std::ifstream in(entry.path());
        if (!in) continue;
        auto t = std::make_unique<Table>();
        t->name = tname;
        std::string line;
        // line0: next_id
        std::getline(in, line);
        try { t->next_id = std::stoll(line); } catch (...) { t->next_id = 1; }
        // line1: uniqueKeys（FIELDS 分隔）
        std::getline(in, line);
        std::stringstream ks(line);
        std::string kset;
        while (std::getline(ks, kset, FIELD_SEP)) {
            std::vector<std::string> kcols;
            std::stringstream ks2(kset);
            std::string c;
            while (std::getline(ks2, c, CELL_SEP))
                if (!c.empty()) kcols.push_back(c);
            if (!kcols.empty()) t->uniqueKeys.push_back(kcols);
        }
        // line2: 列名单
        std::getline(in, line);
        {
            std::stringstream cs(line);
            std::string c;
            while (std::getline(cs, c, CELL_SEP)) {
                ColumnDef cd;
                cd.name = c;
                t->colIndex[c] = t->cols.size();
                t->cols.push_back(cd);
            }
        }
        // 后续行：数据
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::vector<std::string> row;
            std::stringstream rs(line);
            std::string cell;
            while (std::getline(rs, cell, CELL_SEP))
                row.push_back(decCell(cell));
            if (t->cols.empty()) {
                t->cols.reserve(row.size());
                for (size_t i = 0; i < row.size(); ++i) {
                    t->colIndex[std::to_string(i)] = i;
                    ColumnDef cd; cd.name = std::to_string(i);
                    t->cols.push_back(cd);
                }
            }
            while (row.size() < t->cols.size()) row.push_back("");
            t->rows.push_back(std::move(row));
        }
        tables_[tname] = std::move(t);
        any = true;
    }
    return any;
}

void Engine::persist(const std::string& tableName) {
    Table* t = table(tableName);
    if (!t || dir_.empty()) return;
    std::ofstream out(dir_ + "/" + tableName + ".tbl", std::ios::trunc);
    if (!out) return;
    out << t->next_id << "\n";
    for (auto& k : t->uniqueKeys) {
        for (size_t i = 0; i < k.size(); ++i) {
            if (i) out << CELL_SEP;
            out << k[i];
        }
        out << FIELD_SEP;
    }
    out << "\n";
    for (size_t i = 0; i < t->cols.size(); ++i) {
        if (i) out << CELL_SEP;
        out << encCell(t->cols[i].name);
    }
    out << "\n";
    for (auto& row : t->rows) {
        for (size_t i = 0; i < row.size(); ++i) {
            if (i) out << CELL_SEP;
            out << encCell(row[i]);
        }
        out << "\n";
    }
}

void Engine::persistAll() {
    for (auto& kv : tables_) persist(kv.first);
}

}  // namespace evwang::db