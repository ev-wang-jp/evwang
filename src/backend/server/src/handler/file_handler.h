#ifndef EVWANG_FILE_HANDLER_H
#define EVWANG_FILE_HANDLER_H

#include <string>

#include "http/router.h"
#include "util/guard.h"

namespace evwang {

// 文件管理器：前端 web 对服务器文件系统的增删改查（上传/下载/建目录/删除/重命名）。
// 所有文件收拢在 <data_root>/res/files 下，随单根目录一键迁移/删除。
// 权限模型：
//   - 超管：可访问整个 files 根；
//   - 普通用户：仅可访问 共享区 /shared/ 与本账号个人区 /u/<account>/。
class FileHandler {
public:
    static void registerRoutes(http::Router& router, Guard* guard);

private:
    static http::Response listDir(const http::Request& req, Guard* g);
    static http::Response makeDir(const http::Request& req, Guard* g);
    static http::Response upload(const http::Request& req, Guard* g);
    static http::Response download(const http::Request& req, Guard* g);
    static http::Response del(const http::Request& req, Guard* g);
    static http::Response rename(const http::Request& req, Guard* g);
};

}  // namespace evwang

#endif  // EVWANG_FILE_HANDLER_H