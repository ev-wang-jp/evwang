#ifndef EVWANG_NETWORK_REPO_H
#define EVWANG_NETWORK_REPO_H

#include <optional>
#include <string>
#include <vector>

#include "db/engine_conn.h"

namespace evwang {

// 网络网关监听站点（自研 nginx 的站点配置）
struct NetworkSite {
    int64_t id = 0;
    std::string name;
    std::string type;        // static / proxy / api
    std::string bind;        // 0.0.0.0 / 127.0.0.1 / ip
    int port = 80;
    std::string root_path;   // static: 静态根目录
    int spa = 0;             // static: SPA 回退
    std::string target;      // proxy: http://host:port
    int enabled = 1;
    std::string created_at;
};

class NetworkRepo {
public:
    explicit NetworkRepo(db::Conn& conn) : conn_(conn) {}

    int64_t create(const NetworkSite& s);
    std::optional<NetworkSite> findById(int64_t id);
    std::vector<NetworkSite> listAll();
    std::vector<NetworkSite> listEnabled();
    bool update(const NetworkSite& s);
    bool setEnabled(int64_t id, int enabled);
    bool remove(int64_t id);

    db::Conn& conn() { return conn_; }
    const std::string& err() const { return conn_.err(); }

private:
    db::Conn& conn_;
};

}  // namespace evwang

#endif  // EVWANG_NETWORK_REPO_H