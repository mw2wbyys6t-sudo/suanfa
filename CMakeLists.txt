cmake_minimum_required(VERSION 3.21)
project(NexusTransfer VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(NX_BUILD_GUI "Build the Qt Quick/QML desktop client" ON)
option(NX_BUILD_CLI "Build the headless CLI client" ON)
option(NX_BUILD_TESTS "Build automated tests" ON)
option(NX_BUILD_BENCH "Build algorithm benchmarks" ON)
option(NX_BUILD_APP "Build the application layer (needed by GUI and CLI)" ON)

find_package(Threads REQUIRED)
find_package(OpenSSL REQUIRED COMPONENTS Crypto)
find_package(Qt6 6.4 REQUIRED COMPONENTS Core Network Sql Concurrent)

# ---------------------------------------------------------------------------
# nx_core: 纯 C++20 核心层（不依赖 Qt）—— 数据结构、算法、事件总线、密码学工具
# ---------------------------------------------------------------------------
file(GLOB NX_CORE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/core/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/protocol/message.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/data_structures/*.cpp")
add_library(nx_core STATIC ${NX_CORE_SOURCES})
target_include_directories(nx_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(nx_core PUBLIC OpenSSL::Crypto Threads::Threads)
target_compile_options(nx_core PRIVATE -Wall -Wextra -Wno-unused-parameter)

# ---------------------------------------------------------------------------
# nx_engine: Qt 网络/安全/存储/传输引擎
# ---------------------------------------------------------------------------
file(GLOB NX_ENGINE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/security/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/storage/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/network/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/engine/*.cpp")
add_library(nx_engine STATIC ${NX_ENGINE_SOURCES})
target_include_directories(nx_engine PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(nx_engine PUBLIC nx_core Qt6::Core Qt6::Network Qt6::Sql Qt6::Concurrent)
target_compile_options(nx_engine PRIVATE -Wall -Wextra -Wno-unused-parameter)

# ---------------------------------------------------------------------------
# 应用层（业务控制器、可视化控制器、主题）
# ---------------------------------------------------------------------------
if(NX_BUILD_APP OR NX_BUILD_GUI OR NX_BUILD_CLI)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Gui Qml Quick QuickControls2)
    file(GLOB NX_APP_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/application/*.cpp")
    add_library(nx_app STATIC ${NX_APP_SOURCES})
    target_include_directories(nx_app PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(nx_app PUBLIC nx_engine Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2)
    target_compile_options(nx_app PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# ---------------------------------------------------------------------------
# 无界面 CLI 客户端
# ---------------------------------------------------------------------------
if(NX_BUILD_CLI AND TARGET nx_app)
    file(GLOB NX_CLI_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/cli/*.cpp")
    add_executable(nexustransfer-cli ${NX_CLI_SOURCES})
    target_link_libraries(nexustransfer-cli PRIVATE nx_app)
endif()

# ---------------------------------------------------------------------------
# GUI 客户端（Qt Quick / QML）
# ---------------------------------------------------------------------------
if(NX_BUILD_GUI AND TARGET nx_app)
    file(GLOB NX_UI_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/*.cpp")
    file(GLOB NX_UI_QML CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/qml/*.qml")
    file(GLOB NX_UI_QML_COMPONENTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/qml/components/*.qml")
    file(GLOB NX_UI_QML_PAGES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/qml/pages/*.qml")
    file(GLOB NX_UI_QML_VIZ CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/qml/viz/*.qml")
    add_executable(nexustransfer WIN32 MACOSX_BUNDLE ${NX_UI_SOURCES})
    target_link_libraries(nexustransfer PRIVATE nx_app)
    qt_add_resources(nexustransfer "nx_qml"
        PREFIX "/qml"
        BASE "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/qml"
        FILES ${NX_UI_QML} ${NX_UI_QML_COMPONENTS} ${NX_UI_QML_PAGES} ${NX_UI_QML_VIZ})
    if(APPLE)
        set_target_properties(nexustransfer PROPERTIES MACOSX_BUNDLE_BUNDLE_NAME "NexusTransfer")
    endif()
endif()

# ---------------------------------------------------------------------------
# 测试与基准
# ---------------------------------------------------------------------------
if(NX_BUILD_TESTS)
    enable_testing()
    find_package(GTest REQUIRED)
    file(GLOB NX_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/unit/*.cpp")
    add_executable(nx_tests ${NX_TEST_SOURCES})
    target_include_directories(nx_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_CURRENT_SOURCE_DIR}/tests")
    target_link_libraries(nx_tests PRIVATE nx_engine GTest::gtest GTest::gtest_main Qt6::Core Qt6::Network Qt6::Sql Qt6::Concurrent)
    add_test(NAME nx_tests COMMAND nx_tests)
endif()

if(NX_BUILD_BENCH)
    add_executable(nx_bench "${CMAKE_CURRENT_SOURCE_DIR}/tests/benchmark/bench_main.cpp")
    target_link_libraries(nx_bench PRIVATE nx_core)
    add_executable(nx_bench_engine "${CMAKE_CURRENT_SOURCE_DIR}/tests/benchmark/bench_engine.cpp")
    target_link_libraries(nx_bench_engine PRIVATE nx_engine)
endif()
