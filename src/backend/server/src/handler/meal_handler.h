#ifndef EVWANG_MEAL_HANDLER_H
#define EVWANG_MEAL_HANDLER_H

#include "http/router.h"
#include "util/guard.h"

namespace evwang {

// 餐品入口：菜品 / 点击热度 / 上传逻辑已摘到独立 meal_server，
// 主服务仅保留统一鉴权 + 路径透传（把 /api/v1/meal/* 转发到 meal_target）。
class MealHandler {
public:
    static void registerRoutes(http::Router& router, Guard* guard);
};

}  // namespace evwang

#endif  // EVWANG_MEAL_HANDLER_H