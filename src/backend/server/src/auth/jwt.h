#ifndef EVWANG_JWT_H
#define EVWANG_JWT_H

#include <map>
#include <string>

namespace evwang::auth {

struct JwtClaims {
    std::string uid;             // 用户 id（字符串）
    std::string account;
    std::string global_role;
    std::string affiliation;
    int main_level = 0;          // 职级主级 0~6（随令牌透传给子服务做审核鉴权）
    int64_t iat = 0;             // 签发时间（秒）
    int64_t exp = 0;             // 过期时间（秒）
    std::string type = "access"; // access | refresh
};

class Jwt {
public:
    explicit Jwt(std::string secret) : secret_(std::move(secret)) {}

    // 生成令牌
    std::string sign(const JwtClaims& claims) const;
    // 解析并校验签名与过期；成功返回 true
    bool verify(const std::string& token, JwtClaims& out) const;

private:
    std::string secret_;
};

// 随机串（用于 refresh token 原文）
std::string randomToken();

}  // namespace evwang::auth

#endif  // EVWANG_JWT_H