#ifndef EVWANG_LOG_H
#define EVWANG_LOG_H

#include <string>

namespace evwang::log {

enum class Level { Trace, Debug, Info, Warn, Error };

void init(const std::string& dir, Level lvl);
void write(Level lvl, const std::string& msg);

// 便捷宏式函数
void info(const std::string& msg);
void warn(const std::string& msg);
void error(const std::string& msg);

}  // namespace evwang::log

#endif  // EVWANG_LOG_H