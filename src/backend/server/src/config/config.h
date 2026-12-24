#ifndef EVWANG_CONFIG_H
#define EVWANG_CONFIG_H

#include <map>
#include <string>

namespace evwang {

struct DbConfig {
    std::string host = "127.0.0.1";
    int port = 3306;
    std::string user = "evwang";
    std::string password;
    std::string database = "evwang";
};

struct HttpConfig {
    std::string bind = "127.0.0.1";
    int port = 8080;
    // 前端静态产物根目录（设置了后端即直接托管前端，替代 nginx 静态站点）
    std::string static_root = "/home/user/data/web";
    // 独立股票行情服务（stock_server）监听端口。改端口只改这里，主服务代理目标与
    // stock_server 启动时都会读取同一份配置。stock_target 留空时按此端口自动拼接。
    int stock_port = 8000;
    std::string stock_target = "";
    // 独立语言学习服务（language_server）监听端口，同上。
    int language_port = 8001;
    std::string language_target = "";
    // 独立餐品服务（meal_server）监听端口，同上。
    int meal_port = 8002;
    std::string meal_target = "";
    // 独立获客用量服务（lead_server）监听端口，同上。
    int lead_port = 8004;
    std::string lead_target = "";
    // 独立大模型网关服务（llm_server）监听端口，同上。
    // 所有 AI 调用统一走此服务，密钥只存在 llm_server 侧；
    // 免费/收费由 source 标识判断（如 leadapp 已在 lead_server 付过费，此处免费）。
    int llm_port = 8005;
    std::string llm_target = "";
};

struct SmtpConfig {
    std::string bind = "0.0.0.0";
    int port = 25;
    bool enabled = true;
};

// 单个 AI 供应商配置（key 只存服务端，绝不下发客户端）
struct AiProviderConfig {
    std::string base_url;   // 如 https://api.openai.com/v1
    std::string api_key;
    std::string model;      // 默认模型名
};

// 场景：assistant 桌面端把 AI/行情等业务收口到本后端做代理，统一鉴权与隐藏密钥
struct AssistantConfig {
    bool enabled = false;
    AiProviderConfig openai;     // OpenAI
    AiProviderConfig deepseek;   // DeepSeek
    AiProviderConfig doubao;     // 豆包
};

// 阿里云短信服务（验证码）配置。AK/SK 属于敏感项，建议用环境变量注入。
struct SmsConfig {
    bool enabled = false;                              // 是否接入真实短信（false=打桩，仅本地联调）
    std::string access_key_id;                         // AccessKey ID（建议 RAM 子账号）
    std::string access_key_secret;                     // AccessKey Secret
    std::string sign_name = "包头市昆都仑区锐码科技";   // 短信签名名称
    std::string endpoint = "dysmsapi.aliyuncs.com";    // 短信 API 域名
    std::string template_register = "SMS_499110173";         // 注册验证码模板
    std::string template_change_password = "SMS_499245176";  // 修改密码验证码模板
    std::string template_login = "SMS_499240175";            // 登录验证码模板
};

struct Config {
    std::string data_root = "/home/user/data";
    std::string domain = "evwang.com";   // 内网域名
    std::string jwt_secret;                 // 必填，来自环境变量/配置
    std::string mysql_root_password = "123";      // 仅安装脚本一次性使用（MySQL root）
    std::string admin_password = "Admin@123456";  // 首次 bootstrap 超管 admin 的初始密码
    long jwt_access_ttl = 315360000;             // 秒
    long jwt_refresh_ttl = 315360000;          // 秒
    int max_login_fail = 5;
    int lock_minutes = 15;
    DbConfig db;
    HttpConfig http;
    SmtpConfig smtp;
    AssistantConfig assistant;
    SmsConfig sms;

    // 从配置文件加载（简化 key: value 格式，支持行注释 #）
    bool load(const std::string& path);
    // 从默认路径 <root>/config/config.conf 加载
    void loadDefaults() { applyDefaults(); }
    void applyDefaults();
};

}  // namespace evwang

#endif  // EVWANG_CONFIG_H