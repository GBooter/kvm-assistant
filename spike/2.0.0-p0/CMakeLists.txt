# 2.0.0 P0-S1 技术验证 spike（独立，不接入产品构建）。
# 目的：一次性验证 dev 依赖 / DTK QML 组件 / 翻译链 / 测试链 / SPICE 1080p 性能。
# 依据：KVM助手-2.0.0-QML改造实施计划_2026-12-17.md §4 P0、§7 第一步。
cmake_minimum_required(VERSION 3.16)
project(kvm_p0_spike LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# P0 验证点 1：dev 包安装后，Qt6 Qml/Quick + Dtk6 Declarative 可 find_package。
# 目标名预期 Dtk6::Declarative（P0 须实测确认，定 Q7 打包方式）。
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick Test LinguistTools)
find_package(Dtk6 REQUIRED COMPONENTS Core Gui Widget Declarative)

if(NOT TARGET Dtk6::Declarative)
    message(FATAL_ERROR "P0-CHECK: Dtk6::Declarative target NOT FOUND")
endif()
message(STATUS "P0-CHECK: Dtk6::Declarative target OK")

# ---- 翻译链：lrelease en.ts -> en.qm ----
# 注：linglong 层 Qt6 的 qt6_add_translation 不产出可 add_dependencies 的 target，
# spike 改为 configure 阶段直接调 lrelease，生成到 binary dir（P0_QM_PATH 指向此处）。
# 优先 Qt6 本体（/usr/bin/lrelease 是 qtchooser 软链，缺 qt6 配置会失败）。
if(EXISTS /usr/lib/qt6/bin/lrelease)
    set(P0_LRELEASE /usr/lib/qt6/bin/lrelease)
else()
    find_program(P0_LRELEASE NAMES lrelease)
endif()
if(NOT P0_LRELEASE)
    message(FATAL_ERROR "P0-CHECK: lrelease not found")
endif()
execute_process(
    COMMAND ${P0_LRELEASE} ${CMAKE_CURRENT_SOURCE_DIR}/translations/p0_en.ts
            -qm ${CMAKE_CURRENT_BINARY_DIR}/p0_en.qm
    RESULT_VARIABLE P0_LRELEASE_RC
)
if(NOT P0_LRELEASE_RC EQUAL 0)
    message(FATAL_ERROR "P0-CHECK: lrelease failed rc=${P0_LRELEASE_RC}")
endif()
message(STATUS "P0-CHECK: p0_en.qm generated at ${CMAKE_CURRENT_BINARY_DIR}")

# ---- 最小 QML demo ----
# Q7 定案：优先 qt_add_qml_module（类型注册 + qmllint 友好）；
# 若 Qt6 版本不支持，回退分支见 README（qt_add_resources）。
qt_add_executable(p0_minimal
    main.cpp
    uitokens_bridge.cpp
    uitokens_bridge.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../../src/base/uitokens.cpp
)
qt_add_qml_module(p0_minimal
    URI P0
    VERSION 1.0
    QML_FILES
        Minimal.qml
        Tokens.qml
)
target_include_directories(p0_minimal PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../src/base
)
target_compile_definitions(p0_minimal PRIVATE
    P0_QM_PATH="${CMAKE_CURRENT_BINARY_DIR}/p0_en.qm"
)
target_link_libraries(p0_minimal PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick
    Dtk6::Core Dtk6::Gui Dtk6::Widget Dtk6::Declarative
)
# qm 已在 configure 阶段由 lrelease 生成，运行时按 P0_QM_PATH 加载。

# ---- SPICE 渲染性能探针：静态帧喂 QQuickPaintedItem，测 1080p 帧率/CPU ----
qt_add_executable(spice_probe spice_probe.cpp)
target_link_libraries(spice_probe PRIVATE
    Qt6::Core Qt6::Gui Qt6::Quick
)

message(STATUS "P0 targets: p0_minimal, spice_probe; QM: ${P0_QM}")
