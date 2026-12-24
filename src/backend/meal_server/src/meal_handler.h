#ifndef EVWANG_MEAL_HANDLER_H
#define EVWANG_MEAL_HANDLER_H

#include <string>

#include "auth/jwt.h"
#include "http/router.h"

namespace evwang {

// 独立餐品服务（吃了么）：菜品由本服务落库维护，点击热度 / 上传记录均在本服务侧持久化。
// 主服务（main_server）把 /api/v1/meal/* 原样转发到本服务，无需登录即可访问；
// 本服务按需解析 Bearer JWT：匿名按 guest 放行，登录用户解析出真实身份。
//
// 数据库表（复用主服务自研文件引擎，独立数据目录 <root>/db/meal）：
//   users             （引擎 bootstrapSchema 自建，points 默认 0）
//   meal_dishes       菜品（id, name, category, image, clicks, ingredients,
//                      seasonings, method, uploader, uploader_id, created_at,
//                      status, approver_id）
//   meal_ingredients  食材字典（id, name, image），启动时从素材目录自动加载
//   meal_seasonings   调料字典（id, name, image），启动时从素材目录自动加载
//
// 餐饮所有资源统一放 <data-root>/db/meal/ 下（一个目录管完）：
//   数据库表（users / meal_dishes / meal_ingredients / meal_seasonings）
//   cookbook.md          ← 菜谱数据（Markdown 格式，启动时自动解析入 meal_dishes）
//   ingredients/         ← 食材图片，文件名（去扩展名）作为 name
//   seasonings/          ← 调料图片
//   dishes/              ← 菜品图片（可选）
// 审核通过的用户上传菜品会自动回写 cookbook.md。
class MealHandler {
public:
    // jwtSecret 为空时跳过鉴权（仅本地直连调试用），否则必须校验 Bearer token
    static void init(auth::Jwt* jwt, const std::string& resRoot, const std::string& cookbookPath);
    static void registerRoutes(http::Router& router);

    // 素材目录扫描 + cookbook.md 解析入口（可显式调用也可由 init 内自动触发）
    static void loadDefaults(const std::string& resRoot, const std::string& cookbookPath);

private:
    static http::Response ping(const http::Request& req);
    static http::Response listDishes(const http::Request& req);
    static http::Response getDish(const http::Request& req);
    static http::Response addDish(const http::Request& req);
    static http::Response listPendingDishes(const http::Request& req);
    static http::Response reviewDish(const http::Request& req);
    static http::Response clickDish(const http::Request& req);

    static http::Response listIngredients(const http::Request& req);
    static http::Response listSeasonings(const http::Request& req);
};

}  // namespace evwang

#endif  // EVWANG_MEAL_HANDLER_H