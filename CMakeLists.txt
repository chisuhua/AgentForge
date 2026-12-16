cmake_minimum_required(VERSION 3.24)
project(agentforge
    VERSION 0.2.0
    DESCRIPTION "TUI programming assistant built on HydraForge PDK"
    LANGUAGES CXX)

# --- C++ 标准 ---------------------------------------------------------------
# 必须是 C++23：HydraForge 的公共头（agenticdsl/contract/*、agenticdsl/pdk/*）
# 以 C++23 编译，C++20 下消费会出现标准库类型/特性缺失。
# （2026-12-14 修订：原为 C++20 —— 那时 AgentForge 尚未 include 任何 HydraForge 头。）
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

# ---------------------------------------------------------------------------
# HydraForge SDK（D1）
# ---------------------------------------------------------------------------
# 消费方式 = `find_package(hydraforge REQUIRED)` ⇒ `hydraforge::runtime`
# （HydraForge 侧 `AGENTICDSL_INSTALL_SDK=ON` 产出；其 Config 内部再
#  `find_dependency(hydraforge_pdk 0.1)` ⇒ 契约头 + 宏一并可用）。
#
# 2026-12-14 取代了原来的 `FetchContent(HydraForge, GIT_TAG f106c97)`：
# 那个 pin 停在 2026-09-03 ⇒ 落后上游 3.5 个月，等于**没有** pi 对齐成果。
# 现在改为「装 SDK + find_package」，版本漂移由 CMAKE_PREFIX_PATH 指向的 SDK 决定。
#
# `AGENTFORGE_WITH_HYDRAFORGE=OFF` 保留给「仅骨架 + mock」场景（不装 SDK 也能构建
# 那 11 个 hermetic 测试）；默认 ON = 真实消费者。
option(AGENTFORGE_WITH_HYDRAFORGE
       "Link the real HydraForge SDK via find_package(hydraforge)" ON)

if(AGENTFORGE_WITH_HYDRAFORGE)
    find_package(hydraforge REQUIRED)
    message(STATUS "AgentForge: HydraForge SDK ${hydraforge_VERSION} -> hydraforge::runtime")
else()
    message(STATUS "AgentForge: skeleton mode (AGENTFORGE_WITH_HYDRAFORGE=OFF) — mock only")
endif()

# ---------------------------------------------------------------------------
# FTXUI（vendored）
# ---------------------------------------------------------------------------
# ⚠️ 2026-12-14 修订：原实现只 `target_include_directories(vendor/ftxui/include)`
# 并注释写「FTXUI is header-only」—— **该前提是错的**：FTXUI 6.1.9 有 src/
# （119 个 .cpp）。只加 include 路径拿到的是**声明**，链接期必然 undefined reference。
# ⇒ 改为 add_subdirectory 并用它的正式 target（screen / dom / component）。
set(FTXUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(FTXUI_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
set(FTXUI_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(FTXUI_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)   # 别污染 SDK / 系统 install 树
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/vendor/ftxui/CMakeLists.txt")
    add_subdirectory(vendor/ftxui EXCLUDE_FROM_ALL)
    set(AGENTFORGE_HAVE_FTXUI ON)
else()
    set(AGENTFORGE_HAVE_FTXUI OFF)
    message(WARNING "AgentForge: vendor/ftxui 缺失 ⇒ TUI 目标不可用（仅核心库可构建）")
endif()

# ---------------------------------------------------------------------------
# Core 库（client + agents）
# ---------------------------------------------------------------------------
add_library(agentforge_core STATIC
    src/hydraforge_client.cpp
    src/agents/coding_assistant.cpp
    src/agents/doc_writer.cpp
)

target_include_directories(agentforge_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(agentforge_core PUBLIC Threads::Threads)

if(AGENTFORGE_WITH_HYDRAFORGE)
    # PUBLIC：下游（binary / tests）同样需要 HydraForge 头与归档
    target_link_libraries(agentforge_core PUBLIC hydraforge::runtime)
    target_compile_definitions(agentforge_core PUBLIC AGENTFORGE_WITH_HYDRAFORGE=1)
endif()

# ---------------------------------------------------------------------------
# Binary
# ---------------------------------------------------------------------------
add_executable(agentforge src/main.cpp)

target_link_libraries(agentforge PRIVATE agentforge_core)

# 安装到 <prefix>/bin：HydraForge SDK 的 PluginLoader 由可执行文件位置推导
# `<exe_dir>/../lib/pdk` ⇒ 安装态**默认发现** SDK 插件（无需 HYDRAFORGE_PLUGIN_PATH）。
# 开发态从 build/ 直接跑时，用 SDK Config 导出的 `hydraforge_SDK_PLUGIN_ROOT`（CMake 变量）。
install(TARGETS agentforge RUNTIME DESTINATION bin)

# 版本号注入（main.cpp 的启动横幅用）
target_compile_definitions(agentforge PRIVATE AGENTFORGE_VERSION="${PROJECT_VERSION}")

if(AGENTFORGE_HAVE_FTXUI)
    target_link_libraries(agentforge PRIVATE screen dom component)
endif()

target_compile_options(agentforge PRIVATE -Wall -Wextra -Wpedantic)

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
# 前三个是 hermetic（不碰 HydraForge）。`test_hydraforge_consumption` 是
# **第一次真消费**的守卫：构造真实 ChatSession + 注册真实工具，只在
# AGENTFORGE_WITH_HYDRAFORGE=ON 时注册。
option(AGENTFORGE_BUILD_TESTS "Build AgentForge tests" OFF)

if(AGENTFORGE_BUILD_TESTS)
    include(FetchContent)

    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG        v3.5.4
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(Catch2)

    set(AGENTFORGE_TEST_SOURCES
        tests/test_coding_assistant.cpp
        tests/test_doc_writer.cpp
        tests/test_two_agents.cpp
    )
    if(AGENTFORGE_WITH_HYDRAFORGE)
        list(APPEND AGENTFORGE_TEST_SOURCES tests/test_hydraforge_consumption.cpp)
    endif()

    add_executable(agentforge_tests ${AGENTFORGE_TEST_SOURCES})

    target_link_libraries(agentforge_tests
        PRIVATE
            agentforge_core
            Catch2::Catch2WithMain
    )

    target_compile_options(agentforge_tests PRIVATE -Wall -Wextra -Wpedantic)

    enable_testing()
    add_test(NAME agentforge_tests COMMAND agentforge_tests)
endif()

# ---------------------------------------------------------------------------
# Install（Sprint 25+，暂未启用）
# ---------------------------------------------------------------------------
# install(TARGETS agentforge RUNTIME DESTINATION bin)
