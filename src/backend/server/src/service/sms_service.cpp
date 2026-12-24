#include "service/sms_service.h"

#include <openssl/evp.h>
#include <openssl/hmac.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <fstream>
#include <map>
#include <mutex>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include <nlohmann/json.hpp>

#include "db/engine.h"
#include "net/http_client.h"
#include "util/log.h"

namespace evwang {

namespace {

struct Entry {
    std::string code;
    int64_t exp;  // unix 秒（过期时间点）
};

// 打桩缓存：内存 map + 磁盘 JSON 持久化。
// 目的：后端进程重启后验证码不丢失，避免"发送码成功但登录报 invalid sms code"。
// 真实接入短信商后，缓存逻辑不变，仅 send 改为真实下发、stub() 返回 false。
std::mutex g_mutex;
std::unordered_map<std::string, Entry> g_codes;
std::unordered_map<std::string, int64_t> g_lastSend;  // 限频：key -> 上次发送时间
bool g_loaded = false;
SmsConfig g_cfg;

// 持久化文件（相对后端工作目录）。仅用于打桩/缓存重启恢复，真实模式同样保留。
const char* kStubFile = "evwang_sms_stub.json";

constexpr int64_t kTtlSec = 300;     // 5 分钟
constexpr int kCodeLen = 6;
constexpr int64_t kResendSec = 60;   // 同一手机号+场景 60 秒内仅发一次

std::string cacheKey(const std::string& phone, const std::string& scene) {
    return scene + ":" + phone;
}

int64_t nowSec() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

std::string genCode() {
    static std::mt19937 g(static_cast<unsigned int>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count()));
    std::uniform_int_distribution<int> d(0, 9);
    std::string c;
    c.reserve(kCodeLen);
    for (int i = 0; i < kCodeLen; ++i) c += static_cast<char>('0' + d(g));
    return c;
}

// 从磁盘恢复（只加载一次）。文件损坏则忽略，视为空。
void ensureLoaded() {
    if (g_loaded) return;
    g_loaded = true;
    std::ifstream in(kStubFile);
    if (!in.is_open()) return;
    try {
        nlohmann::json j = nlohmann::json::parse(in);
        if (!j.is_object()) return;
        const int64_t now = nowSec();
        for (auto it = j.begin(); it != j.end(); ++it) {
            if (!it.value().is_object()) continue;
            auto code = it.value().value("code", std::string());
            auto exp = it.value().value("exp", int64_t(0));
            if (code.empty()) continue;
            if (exp <= now) continue;  // 加载时直接丢弃已过期码
            g_codes[it.key()] = Entry{code, exp};
        }
    } catch (...) {
        log::warn("SmsService: ignoring corrupted stub file " +
                  std::string(kStubFile));
    }
}

// 把当前内存缓存落盘（调用方须已持有 g_mutex）。
void persistLocked() {
    nlohmann::json j = nlohmann::json::object();
    const int64_t now = nowSec();
    for (auto it = g_codes.begin(); it != g_codes.end();) {
        if (it->second.exp <= now) {
            it = g_codes.erase(it);
            continue;
        }
        j[it->first] = {{"code", it->second.code}, {"exp", it->second.exp}};
        ++it;
    }
    try {
        std::ofstream out(kStubFile, std::ios::trunc);
        out << j.dump();
    } catch (...) {
        // 写入失败不影响内存逻辑，仅失去跨进程持久化能力
    }
}

std::string templateFor(const std::string& scene) {
    if (scene == "register") return g_cfg.template_register;
    if (scene == "login") return g_cfg.template_login;
    if (scene == "change_password") return g_cfg.template_change_password;
    return "";
}

// 从 app_config 表读取某个 key 的值
std::string dbGetConfig(const std::string& key) {
    auto& eng = db::Engine::instance();
    std::vector<std::vector<std::string>> rows;
    eng.query("SELECT config_value FROM app_config WHERE config_key='"
              + key + "' LIMIT 1", rows);
    if (rows.empty()) return "";
    return rows[0].empty() ? "" : rows[0][0];
}

// 从 app_config 表实时拉取管理员在后台保存的短信配置
// 覆盖启动时的 config.conf 默认值，保证管理员保存后立即生效
void reloadConfigFromDb() {
    std::string ak = dbGetConfig("sms_access_key_id");
    std::string sk = dbGetConfig("sms_access_key_secret");
    std::string sign = dbGetConfig("sms_sign_name");
    std::string ep = dbGetConfig("sms_endpoint");

    if (!ak.empty()) g_cfg.access_key_id = ak;
    if (!sk.empty()) g_cfg.access_key_secret = sk;
    if (!sign.empty()) g_cfg.sign_name = sign;
    auto tplReg = dbGetConfig("sms_template_register");
    auto tplChg = dbGetConfig("sms_template_change_password");
    auto tplLogin = dbGetConfig("sms_template_login");
    if (!tplReg.empty()) g_cfg.template_register = tplReg;
    if (!tplChg.empty()) g_cfg.template_change_password = tplChg;
    if (!tplLogin.empty()) g_cfg.template_login = tplLogin;
    if (!ep.empty()) g_cfg.endpoint = ep;
    // 只要 AK/SK 非空就启用真实发送
    if (!g_cfg.access_key_id.empty() && !g_cfg.access_key_secret.empty()) {
        g_cfg.enabled = true;
    }
}

// 阿里云 RPC 签名 v1.0 的 percentEncode 规则（RFC 3986，保留 -_.~）
std::string percentEncode(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    out.reserve(s.size() * 3);
    for (unsigned char c : s) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' ||
            c == '~') {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += hex[(c >> 4) & 0xF];
            out += hex[c & 0xF];
        }
    }
    return out;
}

std::string base64Encode(const unsigned char* data, size_t len) {
    std::string out(4 * ((len + 2) / 3), '\0');
    int n = EVP_EncodeBlock(reinterpret_cast<unsigned char*>(&out[0]), data,
                            static_cast<int>(len));
    out.resize(static_cast<size_t>(n));
    return out;
}

std::string hmacSha1(const std::string& key, const std::string& data) {
    unsigned char md[EVP_MAX_MD_SIZE];
    unsigned int mdLen = 0;
    HMAC(EVP_sha1(), key.data(), static_cast<int>(key.size()),
         reinterpret_cast<const unsigned char*>(data.data()), data.size(), md,
         &mdLen);
    return std::string(reinterpret_cast<char*>(md), mdLen);
}

std::string nonce() {
    static std::mt19937_64 rng(
        std::chrono::high_resolution_clock::now().time_since_epoch().count());
    static const char* hex = "0123456789abcdef";
    std::string s(32, '0');
    for (int i = 0; i < 32; ++i) s[i] = hex[rng() & 0xF];
    return s;
}

std::string utcTimestamp() {
    std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm);
    return std::string(buf);
}

}  // namespace

void SmsService::init(const SmsConfig& cfg) {
    g_cfg = cfg;
}

bool SmsService::stub() {
    return !g_cfg.enabled || g_cfg.access_key_id.empty() ||
           g_cfg.access_key_secret.empty();
}

bool SmsService::send(const std::string& phone, const std::string& scene,
                      std::string& mockCode, std::string& reason) {
    mockCode.clear();
    reason.clear();
    if (phone.empty()) return false;

    // 每次发验证码前，从 app_config 表实时拉取管理员保存的最新短信配置
    reloadConfigFromDb();

    const std::string key = cacheKey(phone, scene);
    {
        std::lock_guard<std::mutex> lk(g_mutex);
        auto it = g_lastSend.find(key);
        if (it != g_lastSend.end() && nowSec() - it->second < kResendSec) {
            reason = "frequent";
            return false;
        }
        g_lastSend[key] = nowSec();
    }

    std::string code = genCode();

    if (!stub() && !sendAliyun(phone, scene, code)) {
        std::lock_guard<std::mutex> lk(g_mutex);
        g_lastSend.erase(key);
        log::warn("SMS send failed phone=" + phone + " scene=" + scene);
        reason = "send_fail";
        return false;
    }

    {
        std::lock_guard<std::mutex> lk(g_mutex);
        ensureLoaded();
        g_codes[key] = Entry{code, nowSec() + kTtlSec};
        persistLocked();
    }

    if (stub()) {
        mockCode = code;
        log::info("SMS(stub) phone=" + phone + " scene=" + scene +
                  " code=" + code);
    } else {
        log::info("SMS sent phone=" + phone + " scene=" + scene);
    }
    return true;
}

bool SmsService::sendAliyun(const std::string& phone, const std::string& scene,
                            const std::string& code) {
    const std::string tpl = templateFor(scene);
    if (tpl.empty()) {
        log::warn("SMS: no template for scene " + scene);
        return false;
    }

    // 公共参数（按 key 排序后参与签名）
    std::map<std::string, std::string> p;
    p["AccessKeyId"] = g_cfg.access_key_id;
    p["Action"] = "SendSms";
    p["Format"] = "JSON";
    p["PhoneNumbers"] = phone;
    p["RegionId"] = "cn-hangzhou";
    p["SignName"] = g_cfg.sign_name;
    p["SignatureMethod"] = "HMAC-SHA1";
    p["SignatureNonce"] = nonce();
    p["SignatureVersion"] = "1.0";
    p["TemplateCode"] = tpl;
    p["TemplateParam"] = "{\"code\":\"" + code + "\"}";
    p["Timestamp"] = utcTimestamp();
    p["Version"] = "2017-05-25";

    std::vector<std::string> keys;
    for (const auto& kv : p) keys.push_back(kv.first);
    std::sort(keys.begin(), keys.end());

    std::string canon;
    for (size_t i = 0; i < keys.size(); ++i) {
        if (i) canon += "&";
        canon += percentEncode(keys[i]) + "=" + percentEncode(p[keys[i]]);
    }

    const std::string stringToSign =
        "GET&" + percentEncode("/") + "&" + percentEncode(canon);
    const std::string mac = hmacSha1(g_cfg.access_key_secret + "&", stringToSign);
    const std::string signature = base64Encode(
        reinterpret_cast<const unsigned char*>(mac.data()), mac.size());

    const std::string url = "https://" + g_cfg.endpoint + "/?" + canon +
                            "&Signature=" + percentEncode(signature);

    const net::HttpResp resp = net::httpRequest(
        "GET", url, {{"Accept", "application/json"}}, "", nullptr, 10000);
    if (!resp.ok) {
        log::warn("SMS http error: " + resp.error);
        return false;
    }

    try {
        const nlohmann::json j = nlohmann::json::parse(resp.body);
        const std::string apiCode = j.value("Code", "");
        if (apiCode != "OK") {
            log::warn("SMS api error code=" + apiCode +
                      " msg=" + j.value("Message", std::string()));
            return false;
        }
    } catch (...) {
        log::warn("SMS api non-json response");
        return false;
    }
    return true;
}

bool SmsService::verify(const std::string& phone, const std::string& scene,
                        const std::string& code) {
    if (phone.empty() || code.empty()) return false;
    std::lock_guard<std::mutex> lk(g_mutex);
    ensureLoaded();
    auto key = cacheKey(phone, scene);
    auto it = g_codes.find(key);
    if (it == g_codes.end()) return false;
    if (it->second.exp < nowSec()) {
        g_codes.erase(it);
        persistLocked();
        return false;
    }
    if (it->second.code != code) return false;
    g_codes.erase(it);  // 一次性消费
    persistLocked();
    return true;
}

}  // namespace evwang