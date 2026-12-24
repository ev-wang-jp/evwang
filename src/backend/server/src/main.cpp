#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <atomic>
#include <thread>
#include <chrono>

#include "auth/jwt.h"
#include "auth/password.h"
#include "config/config.h"
#include "handler/auth_handler.h"
#include "handler/contact_handler.h"
#include "handler/content_handler.h"
#include "handler/mail_handler.h"
#include "handler/department_handler.h"
#include "handler/sys_handler.h"
#include "handler/user_handler.h"
#include "handler/file_handler.h"
#include "handler/assistant_handler.h"
#include "handler/live_handler.h"
#include "handler/squad_handler.h"
#include "handler/vocab_handler.h"
#include "handler/meal_handler.h"
#include "handler/net_handler.h"
#include "handler/project_handler.h"
#include "handler/lead_handler.h"
#include "handler/llm_handler.h"
#include "handler/app_config_handler.h"
#include "handler/chess_handler.h"
#include "handler/video_handler.h"
#include "http/router.h"
#include "http/server.h"
#include "repository/network_repo.h"
#include "repository/user_repo.h"
#include "repository/department_repo.h"
#include "service/sms_service.h"
#include "service/smtp_server.h"
#include "util/guard.h"
#include "util/log.h"

namespace evwang {

namespace {
std::atomic<bool> g_stop{false};
void onSignal(int) { g_stop = true; }
}  // namespace

int run(const std::string& configPath) {
    Config cfg;
    bool hasConfig = false;
    if (std::filesystem::exists(configPath) && cfg.load(configPath)) {
        hasConfig = true;
    } else {
        cfg.applyDefaults();
        const char* secret = std::getenv("EVWANG_JWT_SECRET");
        if (secret && *secret) cfg.jwt_secret = secret;
        const char* root = std::getenv("EVWANG_DATA_ROOT");
        if (root && *root) cfg.data_root = root;
        log::warn("config not found, using defaults");
    }
    (void)hasConfig;

    if (cfg.jwt_secret.empty()) {
        std::cerr << "jwt_secret must be set (config or EVWANG_JWT_SECRET env)\n";
        return 1;
    }

    // 确保数据根目录：db 主库 + res 资源区 + services 子服务
    std::error_code ec;
    for (const char* sub : {"logs", "db/main", "res/files", "res/showcases",
                            "res/videos", "res/softwares", "res/avatars", "services"}) {
        std::filesystem::create_directories(cfg.data_root + "/" + sub, ec);
    }
    log::init(cfg.data_root + "/logs", log::Level::Info);

    // 自研存储引擎：加载 / 初始化内置 schema
    if (!db::Engine::instance().open(cfg.data_root + "/db/main")) {
        log::error("app db open failed: " + db::Engine::instance().err());
        std::cerr << "app db open failed: " + db::Engine::instance().err() + "\n";
        return 1;
    }
    log::info("app db opened, tables=" +
              std::to_string(db::Engine::instance().tableNames().size()));

    // 数据库连接
    db::Conn conn(cfg.db);
    if (!conn.connect()) {
        log::error("mysql connect failed: " + conn.err());
        std::cerr << "mysql connect failed: " + conn.err() + "\n";
        return 1;
    }
    log::info("mysql connected");

    // 幂等迁移：确保 users 表存在 points 字段（旧库补列，避免登录/读用户报 Unknown column）
    {
        auto* t = db::Engine::instance().table("users");
        if (t && !t->hasColumn("points")) {
            if (conn.exec("ALTER TABLE users ADD COLUMN points BIGINT NOT NULL DEFAULT 0 COMMENT 'points' AFTER sub_rank") >= 0) {
                log::info("users.points column added");
            } else {
                log::error("failed to add users.points: " + conn.err());
            }
        }
    }

    // 幂等迁移：确保 users 表存在 avatar 字段（头像文件名，旧库补列）
    {
        auto* t = db::Engine::instance().table("users");
        if (t && !t->hasColumn("avatar")) {
            if (conn.exec("ALTER TABLE users ADD COLUMN avatar VARCHAR(255) DEFAULT ''") >= 0) {
                log::info("users.avatar column added");
            } else {
                log::error("failed to add users.avatar: " + conn.err());
            }
        }
    }

    // 幂等迁移：记录上次登录奖励日期（YYYY-MM-DD），用于内部人员每日登录发放点数
    {
        auto* t = db::Engine::instance().table("users");
        if (t && !t->hasColumn("last_bonus_date")) {
            if (conn.exec("ALTER TABLE users ADD COLUMN last_bonus_date VARCHAR(10) NOT NULL DEFAULT '' COMMENT 'last login bonus date' AFTER points") >= 0) {
                log::info("users.last_bonus_date column added");
            } else {
                log::error("failed to add users.last_bonus_date: " + conn.err());
            }
        }
    }

    // 幂等迁移：确保 departments 表存在 parent_id 字段（上下级关系，旧库补列）
    {
        auto* t = db::Engine::instance().table("departments");
        if (t && !t->hasColumn("parent_id")) {
            if (conn.exec("ALTER TABLE departments ADD COLUMN parent_id BIGINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'parent dept' AFTER id") >= 0) {
                log::info("departments.parent_id column added");
            } else {
                log::error("failed to add departments.parent_id: " + conn.err());
            }
        }
    }

    // 幂等迁移：确保 showcase_items 表存在 images 字段（图片集，旧库补列）
    {
        auto* t = db::Engine::instance().table("showcase_items");
        if (t && !t->hasColumn("images")) {
            if (conn.exec("ALTER TABLE showcase_items ADD COLUMN images VARCHAR(4096) DEFAULT ''") >= 0) {
                log::info("showcase_items.images column added");
            } else {
                log::error("failed to add showcase_items.images: " + conn.err());
            }
        }
    }

    // 幂等迁移：确保部门/阶段等新表存在（旧库补建，兼容新功能）
    {
        auto ensureTable = [&conn](const std::string& createSql, const std::string& table,
                                         const std::string& name) {
            if (!db::Engine::instance().hasTable(table)) {
                if (conn.exec(createSql) >= 0) {
                    log::info(std::string("table created: ") + name);
                } else {
                    log::error(std::string("failed to create ") + name + ": " + conn.err());
                }
            }
        };
        ensureTable(
            "CREATE TABLE departments (id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,"
            "parent_id BIGINT UNSIGNED NOT NULL DEFAULT 0,"
            "name VARCHAR(128) NOT NULL UNIQUE,description VARCHAR(1024) DEFAULT '',"
            "created_by BIGINT UNSIGNED NOT NULL,"
            "created_at DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3)) ENGINE=InnoDB",
            "departments", "departments");
        ensureTable(
            "CREATE TABLE department_managers (dept_id BIGINT UNSIGNED NOT NULL,"
            "user_id BIGINT UNSIGNED NOT NULL,mgr_level TINYINT NOT NULL DEFAULT 1,"
            "created_at DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),"
            "PRIMARY KEY (dept_id,mgr_level)) ENGINE=InnoDB",
            "department_managers", "department_managers");
        ensureTable(
            "CREATE TABLE department_members (dept_id BIGINT UNSIGNED NOT NULL,"
            "user_id BIGINT UNSIGNED NOT NULL,"
            "created_at DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),"
            "PRIMARY KEY (dept_id,user_id)) ENGINE=InnoDB",
            "department_members", "department_members");
        // assistant 聊天 + 视频会议表
        ensureTable(
            "CREATE TABLE chat_channels (id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,"
            "name VARCHAR(128) NOT NULL,kind VARCHAR(16) NOT NULL DEFAULT 'group',"
            "owner_id BIGINT UNSIGNED NOT NULL,"
            "created_at DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),"
            "KEY idx_ch_owner (owner_id)) ENGINE=InnoDB",
            "chat_channels", "chat_channels");
        ensureTable(
            "CREATE TABLE chat_members (channel_id BIGINT UNSIGNED NOT NULL,"
            "user_id BIGINT UNSIGNED NOT NULL,"
            "created_at DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),"
            "PRIMARY KEY (channel_id,user_id)) ENGINE=InnoDB",
            "chat_members", "chat_members");
        ensureTable(
            "CREATE TABLE chat_messages (id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,"
            "channel_id BIGINT UNSIGNED NOT NULL,sender_id BIGINT UNSIGNED NOT NULL,"
            "content TEXT NOT NULL,"
            "created_at DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),"
            "KEY idx_cm_chan (channel_id)) ENGINE=InnoDB",
            "chat_messages", "chat_messages");
        ensureTable(
            "CREATE TABLE meetings (id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,"
            "room_no VARCHAR(16) NOT NULL UNIQUE,name VARCHAR(128) NOT NULL DEFAULT '',"
            "host_id BIGINT UNSIGNED NOT NULL,"
            "status VARCHAR(16) NOT NULL DEFAULT 'open',"
            "created_at DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3)) ENGINE=InnoDB",
            "meetings", "meetings");
        ensureTable(
            "CREATE TABLE meeting_members (meeting_id BIGINT UNSIGNED NOT NULL,"
            "user_id BIGINT UNSIGNED NOT NULL,"
            "created_at DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),"
            "PRIMARY KEY (meeting_id,user_id)) ENGINE=InnoDB",
            "meeting_members", "meeting_members");
        // 开黑大厅表
        ensureTable(
            "CREATE TABLE squads (id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,"
            "code VARCHAR(16) NOT NULL UNIQUE,title VARCHAR(128) NOT NULL,"
            "description VARCHAR(1024) DEFAULT '',host_id BIGINT UNSIGNED NOT NULL,"
            "status VARCHAR(16) NOT NULL DEFAULT 'open',"
            "created_at DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),"
            "KEY idx_sq_host (host_id)) ENGINE=InnoDB",
            "squads", "squads");
        ensureTable(
            "CREATE TABLE squad_members (squad_id BIGINT UNSIGNED NOT NULL,"
            "user_id BIGINT UNSIGNED NOT NULL,"
            "created_at DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),"
            "PRIMARY KEY (squad_id,user_id)) ENGINE=InnoDB",
            "squad_members", "squad_members");
        // 站内信/邮件表：folder 0=收件箱 1=发件箱 2=已删除 3=草稿
        ensureTable(
            "CREATE TABLE mails (id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,"
            "from_user VARCHAR(64) NOT NULL DEFAULT '',to_user VARCHAR(64) NOT NULL DEFAULT '',"
            "subject VARCHAR(255) NOT NULL DEFAULT '',body TEXT,"
            "folder TINYINT NOT NULL DEFAULT 0,state VARCHAR(16) NOT NULL DEFAULT 'inbox',"
            "is_read TINYINT NOT NULL DEFAULT 0,"
            "created_at DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),"
            "KEY idx_mail_to (to_user,folder,is_read),"
            "KEY idx_mail_from (from_user,folder)) ENGINE=InnoDB",
            "mails", "mails");
        ensureTable(
            "CREATE TABLE firewall_ports (id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,"
            "port INT NOT NULL,name VARCHAR(128) NOT NULL DEFAULT '',"
            "description VARCHAR(512) DEFAULT '',enabled TINYINT NOT NULL DEFAULT 1,"
            "created_at DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),"
            "UNIQUE KEY uk_port (port)) ENGINE=InnoDB",
            "firewall_ports", "firewall_ports");
        ensureTable(
            "CREATE TABLE contact_messages (id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,"
            "name VARCHAR(128) NOT NULL DEFAULT '',contact VARCHAR(255) NOT NULL DEFAULT '',"
            "subject VARCHAR(255) DEFAULT '',content TEXT NOT NULL,"
            "status VARCHAR(16) NOT NULL DEFAULT 'new',"
            "created_at DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3)) ENGINE=InnoDB",
            "contact_messages", "contact_messages");
        ensureTable(
            "CREATE TABLE service_logs (id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,"
            "service_id BIGINT UNSIGNED NOT NULL,actor_id BIGINT UNSIGNED NOT NULL,"
            "action VARCHAR(64) NOT NULL,detail TEXT,"
            "created_at DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),"
            "KEY idx_sl_svc (service_id)) ENGINE=InnoDB",
            "service_logs", "service_logs");
        ensureTable(
            "CREATE TABLE points_log (id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,"
            "user_id BIGINT UNSIGNED NOT NULL,account VARCHAR(64) NOT NULL DEFAULT '',"
            "delta BIGINT NOT NULL,balance_after BIGINT NOT NULL DEFAULT 0,"
            "reason VARCHAR(255) NOT NULL DEFAULT '',actor_id BIGINT UNSIGNED NOT NULL DEFAULT 0,"
            "created_at DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),"
            "KEY idx_pl_user (user_id,created_at)) ENGINE=InnoDB",
            "points_log", "points_log");
        ensureTable(
            "CREATE TABLE system_services (id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,"
            "name VARCHAR(128) NOT NULL UNIQUE,description VARCHAR(1024) DEFAULT '',"
            "file_name VARCHAR(255) NOT NULL,file_key VARCHAR(255) NOT NULL,"
            "exec_cmd VARCHAR(1024) NOT NULL,uploader_id BIGINT UNSIGNED NOT NULL,"
            "approver_id BIGINT UNSIGNED DEFAULT NULL,status VARCHAR(16) NOT NULL DEFAULT 'pending',"
            "run_pid BIGINT NOT NULL DEFAULT 0,"
            "created_at DATETIME(3) NOT NULL DEFAULT CURRENT_TIMESTAMP(3),"
            "approved_at DATETIME(3) DEFAULT NULL) ENGINE=InnoDB",
            "system_services", "system_services");
    }

    // 首次启动 bootstrap 超管（董事长）
    UserRepo users(conn);
    log::info("bootstrap: checking super admin (findByAccount)");
    if (!users.findByAccount("admin")) {
        log::info("bootstrap: admin not found, creating");
        UserRecord u;
        u.account = "admin";
        u.display_name = "顶级管理者";
        u.password_hash = auth::hashPassword(cfg.admin_password);
        u.email = "admin@" + cfg.domain;
        u.phone = "15703508497";   // 默认超级管理员手机号，登录时须填写
        u.global_role = "super_admin";
        u.main_level = 6;          // 职级 6 = 董事长
        u.sub_rank = 1;
        u.affiliation = "internal";
        u.status = "enabled";
        int64_t id = users.create(u);
        if (id > 0) {
            log::info("bootstrap super admin created");
        }
    }

    // 首次启动：默认部门树（董事会为顶层，开发部/宣传部/人事部挂其下），董事长归属董事会
    DepartmentRepo depts(conn);
    {
        auto adminRec = users.findByAccount("admin");
        int64_t creatorId = adminRec ? adminRec->id : 0;

        auto existing = depts.listAll();

        // 幂等补齐：确保顶层「董事会」存在
        int64_t boardId = 0;
        for (auto& d : existing) {
            if (d.name == "董事会") { boardId = d.id; break; }
        }
        if (boardId == 0) {
            boardId = depts.create("董事会", "公司治理与重大决策", 0, creatorId);
            existing = depts.listAll();
            log::info("bootstrap: 董事会 department created");
        }

        // 开发部/宣传部/人事部作为董事会下级（幂等，旧库亦挂到董事会下）
        const std::vector<std::pair<std::string, std::string>> seed = {
            {"开发部", "产品研发与工程实施"},
            {"宣传部", "品牌宣传与文化活动"},
            {"人事部", "人力资源、人事与行政"},
        };
        for (const auto& [name, desc] : seed) {
            int64_t id = 0;
            for (auto& d : existing) {
                if (d.name == name) { id = d.id; break; }
            }
            if (id == 0) {
                depts.create(name, desc, boardId, creatorId);
            } else if (boardId > 0 && id != boardId) {
                for (auto& d : existing) {
                    if (d.id == id && d.parent_id != boardId) {
                        depts.update(id, d.name, d.description, boardId);
                        break;
                    }
                }
            }
        }
        log::info("bootstrap: default departments ensured");

        // 董事长归属董事会
        if (creatorId > 0 && boardId > 0 && !depts.isMember(boardId, creatorId)) {
            depts.addMember(boardId, creatorId);
        }
    }

    auth::Jwt jwt(cfg.jwt_secret);
    // 短信服务初始化（注入阿里云配置；未配置则回退打桩）
    SmsService::init(cfg.sms);
    // 鉴权守卫（所有业务 handler 经此解析身份 / 权限点）
    Guard guard(&cfg, &conn, &jwt);
    AuthContext actx{&cfg, &conn, &jwt};

    // 服务器重启后自动拉起所有已批准的守护进程
    ServiceHandler::bootRecovery(conn, cfg);

    http::Router router;
    HealthHandler::registerRoutes(router);
    AuthHandler::registerRoutes(router, &actx);
    UserHandler::registerRoutes(router, &guard);
    DepartmentHandler::registerRoutes(router, &guard);
    MailHandler::registerRoutes(router, &guard);
    ContactHandler::registerRoutes(router, &guard);
    ContentHandler::registerRoutes(router, &guard);
    FileHandler::registerRoutes(router, &guard);
    SysHandler::registerRoutes(router, &guard);
    ServiceHandler::registerRoutes(router, &guard);
    AssistantHandler::registerRoutes(router, &guard);
    LiveHandler::registerRoutes(router, &guard);
    SquadHandler::registerRoutes(router, &guard);
    VocabHandler::registerRoutes(router, &guard);
    MealHandler::registerRoutes(router, &guard);
    NetHandler::registerRoutes(router, &guard);
    ProjectHandler::registerRoutes(router, &guard);
    LeadHandler::registerRoutes(router, &guard);
    LlmHandler::registerRoutes(router, &guard);
    AppConfigHandler::registerRoutes(router, &guard);
    ChessHandler::registerRoutes(router, &guard);
    VideoHandler::registerRoutes(router, &guard);

    // 全局 CORS preflight
    router.add("OPTIONS", "/",
               [](const http::Request&) {
                   http::Response r;
                   r.status = 204;
                   r.body.clear();
                   r.setHeader("Access-Control-Allow-Methods",
                               "GET,POST,PUT,DELETE,OPTIONS");
                   return r;
               });

    // 后端作为统一网络入口：配置了静态目录则直接托管前端（替代 nginx 静态站点）
    if (!cfg.http.static_root.empty()) {
        router.setStaticRoot(cfg.http.static_root, true);
        log::info("static web root: " + cfg.http.static_root);
    }

    http::Gateway gateway;

    // 网络网关：从 network_sites 表构建监听站点。
    //   api     = 本后端（业务 API + 若配置静态根则托管前端）
    //   static  = 纯静态托管（不同站点根目录，可作独立前台页面）
    //   proxy   = 反代到 target
    // 站点列表为空时回退到配置的单一 http.bind:http.port（保证兼容性）。
    {
        bool anySite = false;
        NetworkRepo netRepo(conn);
        std::vector<NetworkSite> sites = netRepo.listEnabled();
        for (const NetworkSite& s : sites) {
            anySite = true;
            http::Router siteRouter(router);  // 复制业务路由（含全部 handler）
            if (s.type == "proxy") {
                siteRouter.setProxyTarget(s.target);
            } else if (s.type == "static") {
                siteRouter.setStaticRoot(s.root_path, s.spa != 0);
            }
            // api 类型：域名根已由 router 复制，保持既有配置静态根。
            gateway.addSite(s.bind, s.port, std::move(siteRouter));
            log::info("gateway site '" + s.name + "' type=" + s.type +
                      " on " + s.bind + ":" + std::to_string(s.port));
        }
        if (!anySite) {
            gateway.addSite(cfg.http.bind, cfg.http.port, router);
            log::info("no network site configured, fallback to single "
                      + cfg.http.bind + ":" + std::to_string(cfg.http.port));
        }
    }

    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);

    // 自建内部邮局 SMTP 收信端（配置开启时）
    std::unique_ptr<SmtpServer> smtp;
    if (cfg.smtp.enabled) {
        smtp = std::make_unique<SmtpServer>(cfg, conn);
        if (smtp->start()) log::info("smtp server started");
        else log::warn("smtp server failed to start (port busy?)");
    }

    log::info("main_server gateway starting");
    std::thread srv([&]() { gateway.run(); });

    while (!g_stop) std::this_thread::sleep_for(std::chrono::seconds(1));
    gateway.stop();
    if (srv.joinable()) srv.join();
    log::info("main_server stopped");
    return 0;
}

}  // namespace evwang

int main(int argc, char** argv) {
    std::string configPath = "/home/user/data/config/config.conf";
    if (argc >= 3 && std::string(argv[1]) == "-c") {
        configPath = argv[2];
    }
    return evwang::run(configPath);
}