#ifndef EVWANG_HTTP_STATIC_H
#define EVWANG_HTTP_STATIC_H

#include <string>

#include "http/request.h"
#include "http/response.h"

namespace evwang::http {

// 静态文件服务：从 root 读取请求路径对应文件并返回。
// - 目录访问自动指向 index.html
// - 未找到文件：若 asSpa 为 true 回退 index.html（前端历史路由），否则 404
// - pathOnly 需为相对路径，禁止向上越界（..）
bool serveStaticFile(const std::string& root, const std::string& pathOnly,
                     bool asSpa, Response& res);

// 根据文件名推断 Content-Type（含 charset=utf-8 的文本类）
std::string staticContentType(const std::string& fileName);

}  // namespace evwang::http

#endif  // EVWANG_HTTP_STATIC_H