cmake_minimum_required(VERSION 3.16)

project(assistant VERSION 0.1 LANGUAGES CXX)

# 发布版本选择：
#   -D ASSISTANT_EDITION=offline  → 离线版（U-Key 激活），定义 ASSISTANT_EDITION_OFFLINE
#   -D ASSISTANT_EDITION=online   → 在线版（账号密码登录），默认
set(ASSISTANT_EDITION "online" CACHE STRING "发布版本: online=在线版(账号密码), offline=离线版(U-Key)")

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets Network SerialPort Sql Multimedia MultimediaWidgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets Network SerialPort Sql Multimedia MultimediaWidgets)
        
set(PROJECT_SOURCES
        main.cpp
        mainwindow.cpp
        mainwindow.h
        mainwindow.ui
        screenshotwidget.h
        screenshotwidget.cpp
        platform/platforminfo.h
        platform/pty.h
        tabs/networktab.h
        tabs/networktab.cpp
        tabs/processtab.h
        tabs/processtab.cpp
        tabs/systemtab.h
        tabs/systemtab.cpp
        tabs/piechart.h
        tabs/piechart.cpp
        tabs/remotectrltab.h
        tabs/remotectrltab.cpp
        tabs/remotetransfertab.h
        tabs/remotetransfertab.cpp
        tabs/softanalyzetab.h
        tabs/softanalyzetab.cpp
        tabs/pegraph.h
        tabs/pegraph.cpp
        tabs/debuggertab.h
        tabs/debuggertab.cpp
        tabs/toolstab.h
        tabs/toolstab.cpp
        tabs/hexeditortab.h
        tabs/hexeditortab.cpp
        tabs/richtexttab.h
        tabs/richtexttab.cpp
        tabs/imagetab.h
        tabs/imagetab.cpp
        tabs/serialtab.h
        tabs/serialtab.cpp
        tabs/netporttab.h
        tabs/netporttab.cpp
        tabs/stocktab.h
        tabs/stocktab.cpp
        tabs/klinechart.h
        tabs/klinechart.cpp
        tabs/aitab.h
        tabs/aitab.cpp
        tabs/mappingtab.h
        tabs/mappingtab.cpp
        common/mdrender.h
        common/mdrender.cpp
        common/pdfparser.h
        common/pdfparser.cpp
        common/sshaskpass.h
        common/sshclient.h
        common/ansiparser.h
        common/ansiparser.cpp
        common/appnetwork.h
        common/appnetwork.cpp
        common/appsettings.h
        common/appsettings.cpp
        tabs/mdtooltab.h
        tabs/mdtooltab.cpp
        tabs/regexptab.h
        tabs/regexptab.cpp
        tabs/encodingtab.h
        tabs/encodingtab.cpp
        tabs/formattab.h
        tabs/formattab.cpp
        tabs/clipboardtab.h
        tabs/clipboardtab.cpp
        tabs/httpclienttab.h
        tabs/httpclienttab.cpp
        tabs/diagtab.h
        tabs/diagtab.cpp
        tabs/servicetab.h
        tabs/servicetab.cpp
        tabs/packettab.h
        tabs/packettab.cpp
        tabs/difftab.h
        tabs/difftab.cpp
        tabs/databasetab.h
        tabs/databasetab.cpp
        tabs/bulkrenametab.h
        tabs/bulkrenametab.cpp
        tabs/sysreporttab.h
        tabs/sysreporttab.cpp
        tabs/jwttab.h
        tabs/jwttab.cpp
        tabs/logtailtab.h
        tabs/logtailtab.cpp
        tabs/dirscantab.h
        tabs/dirscantab.cpp
        tabs/timertab.h
        tabs/timertab.cpp
        tabs/convtab.h
        tabs/convtab.cpp
        tabs/colorpicktab.h
        tabs/colorpicktab.cpp
        tabs/settingstab.h
        tabs/settingstab.cpp
        tabs/languagetab.h
        tabs/languagetab.cpp
        tabs/hackertab.h
        tabs/hackertab.cpp
        tabs/videomeetingtab.h
        tabs/videomeetingtab.cpp
        tabs/chattab.h
        tabs/chattab.cpp
        tabs/leaguetab.h
        tabs/leaguetab.cpp
        tabs/squadtab.h
        tabs/squadtab.cpp
        tabs/lol/lolpanel.h
        tabs/lol/lcu_client.h
        tabs/lol/lcu_client.cpp
        tabs/lol/lol_domain.h
        tabs/lol/lol_services.h
        tabs/lol/lol_services.cpp
        tabs/lol/lolpanel.h
        tabs/lol/lolpanel.cpp
        tabs/lol/loloverlay.h
        tabs/lol/loloverlay.cpp
        tabs/registrytab.h
        tabs/registrytab.cpp
        tabs/filesearchtab.h
        tabs/filesearchtab.cpp
        tabs/dataconverttab.h
        tabs/dataconverttab.cpp
        tabs/launchertab.h
        tabs/launchertab.cpp
        tabs/cleantab.h
        tabs/cleantab.cpp
        tabs/perfmonitortab.h
        tabs/perfmonitortab.cpp
        tabs/screentab.h
        tabs/screentab.cpp
        tabs/audiotab.h
        tabs/audiotab.cpp
        tabs/filetab.h
        tabs/filetab.cpp
        tabs/pdftab.h
        tabs/pdftab.cpp
        tabs/usertab.h
        tabs/usertab.cpp
        common/authmanager.h
        common/authmanager.cpp
        common/authservice.h
        common/authservice.cpp
        common/liveapi.h
        common/liveapi.cpp
        common/restapi.h
        common/restapi.cpp
)

# 按平台选择实现文件
if(WIN32)
    list(APPEND PROJECT_SOURCES platform/platforminfo_win.cpp platform/pty_win.cpp)
elseif(APPLE)
    list(APPEND PROJECT_SOURCES platform/platforminfo_mac.cpp platform/pty_unix.cpp)
else()
    list(APPEND PROJECT_SOURCES platform/platforminfo_linux.cpp platform/pty_unix.cpp)
endif()

if(${QT_VERSION_MAJOR} GREATER_EQUAL 6)
    qt_add_executable(assistant
        WIN32
        MANUAL_FINALIZATION
        ${PROJECT_SOURCES}
    )
else()
    if(ANDROID)
        add_library(assistant SHARED
            ${PROJECT_SOURCES}
        )
    else()
        add_executable(assistant
            ${PROJECT_SOURCES}
        )
    endif()
endif()

target_link_libraries(assistant PRIVATE
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Network
    Qt${QT_VERSION_MAJOR}::SerialPort
    Qt${QT_VERSION_MAJOR}::Sql
    Qt${QT_VERSION_MAJOR}::Multimedia
    Qt${QT_VERSION_MAJOR}::MultimediaWidgets
)

# 源码含中文字符串，强制 MSVC 按 UTF-8 解析（否则默认 GBK 代码页会误判字符串字面量）
if(MSVC)
    target_compile_options(assistant PRIVATE /utf-8)
endif()

# SSH_ASKPASS 辅助程序：Windows 原生 OpenSSH 无 sshpass，用 SSH_ASKPASS 机制提供密码。
# 输出到与 assistant 相同的目录，运行时由 sshaskpass.h 中的 helperPath() 定位。
if(WIN32)
    add_executable(sshaskpass sshaskpass_main.cpp)
    target_compile_definitions(sshaskpass PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(sshaskpass PRIVATE /utf-8)
    add_dependencies(assistant sshaskpass)
endif()

# 依据所选版本注入编译期宏
if(ASSISTANT_EDITION STREQUAL "offline")
    target_compile_definitions(assistant PRIVATE ASSISTANT_EDITION_OFFLINE)
endif()

# 说明：已接入 evwang 服务端真实鉴权（在线登录 → Bearer → /auth/me 拉取用户资料）。
# 若需要暂时离线放行，取消注释下面这行即可。
# target_compile_definitions(assistant PRIVATE ASSISTANT_SKIP_SERVER_AUTH)

# 添加源码根目录为 include 路径，让 tabs/ 下的文件能引用 platform/
target_include_directories(assistant PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# Windows 平台需要链接的系统库
if(WIN32)
    target_link_libraries(assistant PRIVATE iphlpapi psapi advapi32)
endif()

if(${QT_VERSION} VERSION_LESS 6.1.0)
    set_target_properties(assistant PROPERTIES
        WIN32_EXECUTABLE TRUE
        MACOSX_BUNDLE TRUE
    )
endif()

add_custom_command(TARGET assistant POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/tools $<TARGET_FILE_DIR:assistant>/tools)

# sshaskpass 可执行文件复制到 assistant 输出目录（assistant 已依赖 sshaskpass，方向单一不构成循环）
add_custom_command(TARGET assistant POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:sshaskpass>
        $<TARGET_FILE_DIR:assistant>)