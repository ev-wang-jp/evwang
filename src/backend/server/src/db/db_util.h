#ifndef EVWANG_DB_UTIL_H
#define EVWANG_DB_UTIL_H

#include <string>

namespace evwang::db {

// 字符串转义（引号/反斜杠/控制字符），自研 tokenizer 可正确还原字符串字面量
std::string escape(const std::string& s);

// 以 = 引号包裹一个整数字符串（防注入）
std::string quoteInt(const std::string& s);

}  // namespace evwang::db

#endif  // EVWANG_DB_UTIL_H