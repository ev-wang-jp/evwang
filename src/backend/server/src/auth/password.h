#ifndef EVWANG_PASSWORD_H
#define EVWANG_PASSWORD_H

#include <string>

namespace evwang::auth {

// 生成加盐哈希串：pbkdf2$<iter>$<salt_b64>$<hash_b64>
std::string hashPassword(const std::string& password);
// 校验密码是否匹配存储的哈希串
bool verifyPassword(const std::string& password, const std::string& stored);
// 密码强度：长度 >= 8 且含字母和数字
bool passwordWeak(const std::string& password);

}  // namespace evwang::auth

#endif  // EVWANG_PASSWORD_H