cmake_minimum_required(VERSION 3.10)
project(wlang_compiler CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

if(WIN32)
    set(WLANG_BIN_NAME "wlang_win")
elseif(APPLE)
    set(WLANG_BIN_NAME "wlang_mac")
else()
    set(WLANG_BIN_NAME "wlang_linux")
endif()

add_executable(wlang
    main.cpp
    frontend/ast.cpp
    frontend/lexer.cpp
    frontend/parser.cpp
    frontend/typecheck.cpp
    ir/ir.cpp
    ir/ir_opt.cpp
    ir/regalloc.cpp
    ir/dwarf.cpp
    passes/fold.cpp
    passes/monomorph.cpp
    passes/deadcode.cpp
    passes/cse.cpp
    passes/deadstore.cpp
    passes/inline.cpp
    passes/licm.cpp
    passes/static_analysis.cpp
    backend/x86_64/codegen.cpp
    backend/x86_64/machine_code.cpp
    backend/arm64_linux/codegen.cpp
    backend/arm64_linux/emitter.cpp
    backend/c/codegen.cpp
)

target_include_directories(wlang PRIVATE
    frontend
    ir
    backend/x86_64
    backend/arm64_linux
    backend/c
)

set_target_properties(wlang PROPERTIES
    OUTPUT_NAME ${WLANG_BIN_NAME}
)

if(MSVC)
    target_compile_options(wlang PRIVATE /utf-8)
    target_compile_definitions(wlang PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()