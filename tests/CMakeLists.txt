cmake_minimum_required(VERSION 3.16)
project(galgame_core_tests CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 核心代码禁用异常与 RTTI，host 测试必须使用同等约束编译
if(MSVC)
    # 去掉 CMake 默认的 /EHsc 与 /GR，避免与禁用异常的选项冲突
    string(REPLACE "/EHsc" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
    string(REPLACE "/GR" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
    add_compile_options(/W4 /utf-8 /EHs-c- /GR-)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -fno-exceptions -fno-rtti)
endif()

add_executable(core_tests
    test_main.cpp
    test_state.cpp
    test_diag.cpp
    test_guard.cpp
    test_loader.cpp
    test_validator.cpp
    test_machine.cpp
    test_manager.cpp
    test_integration.cpp
    test_manifest.cpp
    test_resource_provider.cpp
    test_gamepack.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../source/core/state.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../source/core/diag.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../source/core/guard.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../source/core/graph.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../source/core/validator.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../source/core/machine.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../source/core/manager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../source/manifest/manifest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../source/platform/filesystem_provider.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../source/platform/file_save_backend.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../source/gamepack/game_pack.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../source/gamepack/pack_validation.cpp
)

target_include_directories(core_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../source
    ${CMAKE_CURRENT_SOURCE_DIR}/../include
)

# 多配置生成器也输出到构建根目录，保证 tests/build/core_tests 可直接运行
set_target_properties(core_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${CMAKE_BINARY_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL "${CMAKE_BINARY_DIR}"
)
