cmake_minimum_required(VERSION 3.16)
project(language_server CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# 复用主服务（../server）的 http / net / util / db / auth 通用层源码
set(SERVER_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../server/src)

# ---------- 依赖查找 ----------
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../server/third_party/nlohmann/json.hpp")
  find_path(NLOHMANN_JSON_INCLUDE_DIR nlohmann/json.hpp)
endif()
# OpenSSL（JWT HMAC 签名校验） / Threads
find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)

add_executable(language_server
  src/main.cpp
  src/language_handler.cpp
  ${SERVER_SRC}/http/server.cpp
  ${SERVER_SRC}/http/router.cpp
  ${SERVER_SRC}/http/request.cpp
  ${SERVER_SRC}/http/response.cpp
  ${SERVER_SRC}/http/static_file.cpp
  ${SERVER_SRC}/net/http_client.cpp
  ${SERVER_SRC}/util/log.cpp
  ${SERVER_SRC}/util/string.cpp
  ${SERVER_SRC}/util/time.cpp
  ${SERVER_SRC}/db/engine.cpp
  ${SERVER_SRC}/db/runtime.cpp
  ${SERVER_SRC}/auth/jwt.cpp
)

target_include_directories(language_server PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${SERVER_SRC}
  ${CMAKE_CURRENT_SOURCE_DIR}/../server/third_party
)

target_link_libraries(language_server PRIVATE
  OpenSSL::SSL
  OpenSSL::Crypto
  Threads::Threads
)

if(NLOHMANN_JSON_INCLUDE_DIR)
  target_include_directories(language_server PRIVATE ${NLOHMANN_JSON_INCLUDE_DIR})
endif()