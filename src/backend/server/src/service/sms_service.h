#ifndef EVWANG_SMS_SERVICE_H
#define EVWANG_SMS_SERVICE_H

#include <string>

#include "config/config.h"

namespace evwang {

// 短信验证码服务：生成、下发并校验验证码。
// 打桩模式（未配置真实短信）：仅生成并暂存验证码，不下发，直接返回明文供前端展示。
// 真实模式（sms.enabled 且已配置 AK/SK）：调用阿里云 SendSms 下发，不返回明文。
class SmsService {
public:
    // 启动时注入阿里云短信配置（未调用则视为未配置 → 打桩模式）。
    static void init(const SmsConfig& cfg);

    // 生成 6 位验证码并下发到 phone（与 scene 绑定，默认 5 分钟有效）。
    // 成功返回 true；打桩模式下 mockCode 返回明文（供本地联调），真实模式为空串。
    // 同一手机号+场景默认 60 秒内仅允许发送一次。
    // reason 输出失败原因（"frequent" / "send_fail"）；成功则为空。
    static bool send(const std::string& phone, const std::string& scene,
                     std::string& mockCode, std::string& reason);

    // 校验验证码是否正确；正确即消费删除（一次性）。失败/过期返回 false。
    static bool verify(const std::string& phone, const std::string& scene,
                       const std::string& code);

    // 是否处于打桩模式（未接入真实短信）。供前端提示与日志使用。
    static bool stub();

private:
    static bool sendAliyun(const std::string& phone, const std::string& scene,
                           const std::string& code);
};

}  // namespace evwang

#endif  // EVWANG_SMS_SERVICE_H