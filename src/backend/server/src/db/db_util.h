#ifndef EVWANG_DB_UTIL_H
#define EVWANG_DB_UTIL_H

#include <string>

// 自研存储引擎：不再依赖 MySQL。保留不透明指针以兼容旧接口签名。
struct MYSQL;

namespace evwang::db {

// 与 MySQL 兼容的转义（引号/反斜杠/控制字符），自研 tokenizer 可正确还原字符串字面量
std::string escape(MYSQL* conn, const std::string& s);

// 以 = 引号包裹一个整数字符串（防注入）
std::string quoteInt(const std::string& s);

}  // namespace evwang::db

#endif  // EVWANG_DB_UTIL_H