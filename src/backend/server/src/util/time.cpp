#include "util/time.h"

#include <cstdio>
#include <cstring>
#include <ctime>
#include <cstdlib>

namespace evwang::time_util {

int64_t nowSec() {
    return (int64_t)std::time(nullptr);
}

std::string nowUtc() {
    return addSecondsUtc(0);
}

std::string addSecondsUtc(int64_t seconds) {
    std::time_t t = std::time(nullptr) + seconds;
    std::tm tmv;
    std::memset(&tmv, 0, sizeof(tmv));
#if defined(_WIN32)
    // MSVC 无 gmtime_r，用 gmtime_s（线程安全）
    gmtime_s(&tmv, &t);
#else
    gmtime_r(&t, &tmv);
#endif
    char buf[40];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tmv);
    return buf;
}

int64_t parseUtc(const std::string& s) {
    if (s.size() < 19) return 0;
    std::tm tmv;
    std::memset(&tmv, 0, sizeof(tmv));
    int y, mo, d, h, mi, se;
    if (sscanf(s.c_str(), "%d-%d-%d %d:%d:%d",
               &y, &mo, &d, &h, &mi, &se) != 6) return 0;
    tmv.tm_year = y - 1900;
    tmv.tm_mon = mo - 1;
    tmv.tm_mday = d;
    tmv.tm_hour = h;
    tmv.tm_min = mi;
    tmv.tm_sec = se;
    tmv.tm_isdst = 0;
#if defined(_WIN32)
    // MSVC 无 timegm，用 _mkgmtime（等价：按 UTC 解释 tm -> time_t）
    return (int64_t)_mkgmtime(&tmv);
#else
    return (int64_t)timegm(&tmv);
#endif
}

}  // namespace evwang::time_util