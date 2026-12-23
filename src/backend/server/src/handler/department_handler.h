#ifndef EVWANG_DEPARTMENT_HANDLER_H
#define EVWANG_DEPARTMENT_HANDLER_H

#include <string>

#include "http/router.h"
#include "http/response.h"
#include "util/guard.h"

namespace evwang {

// 部门机制：6 级超管创建部门、指派多级管理员（大/中/小）、管理成员
class DepartmentHandler {
public:
    static void registerRoutes(http::Router& router, Guard* guard);

    static http::Response list(const http::Request& req, Guard* g);
    static http::Response detail(const http::Request& req, Guard* g);
    static http::Response create(const http::Request& req, Guard* g);
    static http::Response update(const http::Request& req, Guard* g);
    static http::Response del(const http::Request& req, Guard* g);
    static http::Response setManager(const http::Request& req, Guard* g);
    static http::Response addMember(const http::Request& req, Guard* g);
    static http::Response removeMember(const http::Request& req, Guard* g);

private:
    static std::string pathId(const std::string& pathOnly);
};

}  // namespace evwang

#endif  // EVWANG_DEPARTMENT_HANDLER_H