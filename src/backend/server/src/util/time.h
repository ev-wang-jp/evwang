#ifndef EVWANG_TIME_H
#define EVWANG_TIME_H

#include <cstdint>
#include <string>

namespace evwang::time_util {

// 当前 UTC 字符串，格式 "2026-10-29 12:00:00.000"
std::string nowUtc();
// 当前 UTC 时间戳（秒）
int64_t nowSec();
// 在 nowUtc 基础上加 seconds 秒（用于过期时间）
std::string addSecondsUtc(int64_t seconds);
// 解析 "2026-10-29 12:00:00.000" 为 unix 秒；失败返回 0
int64_t parseUtc(const std::string& s);

}  // namespace evwang::time_util

#endif  // EVWANG_TIME_H