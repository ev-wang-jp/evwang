#include "config/config.h"

#include <fstream>
#include <sstream>

namespace evwang {

void Config::applyDefaults() {
    // 结构性默认值已在各字段初始化，此处仅确保非空 data_root
    if (data_root.empty()) data_root = "/home/user/data";
    if (http.static_root.empty()) http.static_root = "/home/user/data/web";
    // 独立子服务代理目标：未显式配置 target 时，按端口自动拼接，实现「改一处端口两端生效」
    if (http.stock_target.empty())
        http.stock_target = "http://127.0.0.1:" + std::to_string(http.stock_port);
    if (http.language_target.empty())
        http.language_target = "http://127.0.0.1:" + std::to_string(http.language_port);
    if (http.meal_target.empty())
        http.meal_target = "http://127.0.0.1:" + std::to_string(http.meal_port);
    if (http.lead_target.empty())
        http.lead_target = "http://127.0.0.1:" + std::to_string(http.lead_port);
    if (http.llm_target.empty())
        http.llm_target = "http://127.0.0.1:" + std::to_string(http.llm_port);
    if (http.chess_target.empty())
        http.chess_target = "http://127.0.0.1:" + std::to_string(http.chess_port);
    if (http.video_target.empty())
        http.video_target = "http://127.0.0.1:" + std::to_string(http.video_port);
}

bool Config::load(const std::string& path) {
    std::ifstream in(path);
    if (!in) return false;

    std::string line;
    while (std::getline(in, line)) {
        // 去掉行首空白，跳过空行与注释
        size_t start = line.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) continue;
        if (line[start] == '#') continue;

        size_t eq = line.find('=', start);
        if (eq == std::string::npos) continue;

        std::string key = line.substr(start, eq - start);
        std::string val = line.substr(eq + 1);
        // 去两侧空白
        key = key.substr(0, key.find_last_not_of(" \t\r\n") + 1);
        val = val.substr(val.find_first_not_of(" \t\r\n"));
        size_t end = val.find_last_not_of(" \t\r\n");
        val = end == std::string::npos ? "" : val.substr(0, end + 1);
        if (val.size() >= 2 && val.front() == '"' && val.back() == '"') {
            val = val.substr(1, val.size() - 2);
        }

        if (key == "data_root") data_root = val;
        else if (key == "domain") domain = val;
        else if (key == "jwt_secret") jwt_secret = val;
        else if (key == "mysql.root_password") mysql_root_password = val;
        else if (key == "bootstrap.admin_password") admin_password = val;
        else if (key == "jwt_access_ttl") jwt_access_ttl = std::stol(val);
        else if (key == "jwt_refresh_ttl") jwt_refresh_ttl = std::stol(val);
        else if (key == "max_login_fail") max_login_fail = std::stoi(val);
        else if (key == "lock_minutes") lock_minutes = std::stoi(val);
        else if (key == "db.host") db.host = val;
        else if (key == "db.port") db.port = std::stoi(val);
        else if (key == "db.user") db.user = val;
        else if (key == "db.password") db.password = val;
        else if (key == "db.database") db.database = val;
        else if (key == "http.bind") http.bind = val;
        else if (key == "http.port") http.port = std::stoi(val);
        else if (key == "http.static_root") http.static_root = val;
        else if (key == "http.stock_port") http.stock_port = std::stoi(val);
        else if (key == "http.stock_target") http.stock_target = val;
        else if (key == "http.language_port") http.language_port = std::stoi(val);
        else if (key == "http.language_target") http.language_target = val;
        else if (key == "http.meal_port") http.meal_port = std::stoi(val);
        else if (key == "http.meal_target") http.meal_target = val;
        else if (key == "http.lead_port") http.lead_port = std::stoi(val);
        else if (key == "http.lead_target") http.lead_target = val;
        else if (key == "http.llm_port") http.llm_port = std::stoi(val);
        else if (key == "http.llm_target") http.llm_target = val;
        else if (key == "http.chess_port") http.chess_port = std::stoi(val);
        else if (key == "http.chess_target") http.chess_target = val;
        else if (key == "http.video_port") http.video_port = std::stoi(val);
        else if (key == "http.video_target") http.video_target = val;
        else if (key == "smtp.bind") smtp.bind = val;
        else if (key == "smtp.port") smtp.port = std::stoi(val);
        else if (key == "smtp.enabled") smtp.enabled = (val == "true" || val == "1");
        else if (key == "assistant.enabled") assistant.enabled = (val == "true" || val == "1");
        else if (key == "assistant.ai.openai.url") assistant.openai.base_url = val;
        else if (key == "assistant.ai.openai.key") assistant.openai.api_key = val;
        else if (key == "assistant.ai.openai.model") assistant.openai.model = val;
        else if (key == "assistant.ai.deepseek.url") assistant.deepseek.base_url = val;
        else if (key == "assistant.ai.deepseek.key") assistant.deepseek.api_key = val;
        else if (key == "assistant.ai.deepseek.model") assistant.deepseek.model = val;
        else if (key == "assistant.ai.doubao.url") assistant.doubao.base_url = val;
        else if (key == "assistant.ai.doubao.key") assistant.doubao.api_key = val;
        else if (key == "assistant.ai.doubao.model") assistant.doubao.model = val;
        else if (key == "sms.enabled") sms.enabled = (val == "true" || val == "1");
        else if (key == "sms.access_key_id") sms.access_key_id = val;
        else if (key == "sms.access_key_secret") sms.access_key_secret = val;
        else if (key == "sms.sign_name") sms.sign_name = val;
        else if (key == "sms.endpoint") sms.endpoint = val;
        else if (key == "sms.template_register") sms.template_register = val;
        else if (key == "sms.template_change_password") sms.template_change_password = val;
        else if (key == "sms.template_login") sms.template_login = val;
    }
    applyDefaults();
    return true;
}

}  // namespace evwang