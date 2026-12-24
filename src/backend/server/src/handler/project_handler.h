#ifndef EVWANG_PROJECT_HANDLER_H
#define EVWANG_PROJECT_HANDLER_H

#include "http/router.h"
#include "util/guard.h"

namespace evwang {

// 自营项目：公开页面，数据源为项目管理中的项目（res/projects.json），默认无数据
// 项目管理：res/projects.json，字段为 名称/重要性/成员/版本/介绍
// 权限：列表 1 级及以上可见；创建/编辑/删除/成员管理 4 级及以上
class ProjectHandler {
public:
    static void registerRoutes(http::Router& router, Guard* guard);

    // 自营项目（公开列表，由项目管理数据驱动，仅展示介绍/版本/下载）
    static http::Response list(const http::Request& req, Guard* g);

    // 项目管理（内部增删改查 + 成员管理）
    static http::Response pmList(const http::Request& req, Guard* g);
    static http::Response pmCreate(const http::Request& req, Guard* g);
    static http::Response pmUpdate(const http::Request& req, Guard* g);
    static http::Response pmRemove(const http::Request& req, Guard* g);
    static http::Response pmAddMember(const http::Request& req, Guard* g);
    static http::Response pmRemoveMember(const http::Request& req, Guard* g);

    // 项目附件：上传主页 MD 文档 / 安装包（落盘到静态托管目录，自营项目页直接暴露）
    static http::Response pmUploadDoc(const http::Request& req, Guard* g);
    static http::Response pmUploadPkg(const http::Request& req, Guard* g);
};

}  // namespace evwang

#endif  // EVWANG_PROJECT_HANDLER_H