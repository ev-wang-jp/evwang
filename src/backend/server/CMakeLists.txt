cmake_minimum_required(VERSION 3.16)
project(main_server CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# ---------- 依赖查找 ----------
# 嵌入 nlohmann/json（发现于系统，否则用 bundled 头文件）
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/json.hpp")
  find_path(NLOHMANN_JSON_INCLUDE_DIR nlohmann/json.hpp)
endif()
# OpenSSL（JWT HMAC / 哈希）
find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)

add_executable(main_server
  src/main.cpp
  src/config/config.cpp
  src/util/log.cpp
  src/util/string.cpp
  src/util/time.cpp
  src/util/guard.cpp
  src/db/engine_conn.cpp
  src/db/db_util.cpp
  src/db/engine.cpp
  src/db/runtime.cpp
  src/auth/password.cpp
  src/auth/jwt.cpp
  src/http/server.cpp
  src/http/router.cpp
  src/http/request.cpp
  src/http/response.cpp
  src/http/static_file.cpp
  src/net/http_client.cpp
  src/repository/user_repo.cpp
  src/repository/token_repo.cpp
  src/repository/network_repo.cpp
  src/repository/service_repo.cpp
  src/repository/department_repo.cpp
  src/handler/auth_handler.cpp
  src/handler/user_handler.cpp
  src/handler/department_handler.cpp
  src/handler/file_handler.cpp
  src/handler/mail_handler.cpp
  src/handler/contact_handler.cpp
  src/handler/content_handler.cpp
  src/handler/sys_handler.cpp
  src/handler/assistant_handler.cpp
  src/handler/live_handler.cpp
  src/handler/squad_handler.cpp
  src/handler/vocab_handler.cpp
  src/handler/meal_handler.cpp
  src/handler/net_handler.cpp
  src/handler/project_handler.cpp
  src/handler/lead_handler.cpp
  src/handler/llm_handler.cpp
  src/handler/app_config_handler.cpp
  src/handler/chess_handler.cpp
  src/handler/video_handler.cpp
  src/service/mail_service.cpp
  src/service/smtp_server.cpp
  src/service/sms_service.cpp
)

target_include_directories(main_server PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
target_link_libraries(main_server PRIVATE
  OpenSSL::SSL
  OpenSSL::Crypto
  Threads::Threads
)

if(NLOHMANN_JSON_INCLUDE_DIR)
  target_include_directories(main_server PRIVATE ${NLOHMANN_JSON_INCLUDE_DIR})
endif()