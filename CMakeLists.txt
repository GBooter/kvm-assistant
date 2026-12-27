cmake_minimum_required(VERSION 3.16)

project(kvm-assistant
    VERSION 2.0.20
    DESCRIPTION "KVM assistant for deepin 25"
    HOMEPAGE_URL "https://github.com/kvmassistant/kvm-assistant"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

include(GNUInstallDirs)
include(CTest)

# appId 单一来源（2026-12-06 已定稿）：desktop basename / 应用图标 / DConfig meta 目录 /
# configId / 单实例 key 全部由此派生。polkit action 属 helper 安全域，独立使用
# org.kvmassistant.*，不与 appId 混用。
set(KVM_ASSISTANT_APP_ID "io.github.kvmassistant")

add_compile_definitions(
    APP_VERSION="${PROJECT_VERSION}"
    APP_ID="${KVM_ASSISTANT_APP_ID}"
    APP_CONFIG_ID="${KVM_ASSISTANT_APP_ID}.settings"
    KVM_ASSISTANT_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    APP_TRANSLATIONS_DIR="${CMAKE_INSTALL_FULL_DATADIR}/kvm-assistant/translations"
)

# 2.0.0 P7：QML 为唯一 UI 后端（旧 Widgets 层已删除，Q12 定案 A）。
# 1.4.1 签字行为由 evidence/deb/kvm-assistant_1.4.1-1_amd64.deb 与 build-1.4.1 保留可回装。
# 保留 KVM_UI_BACKEND 缓存变量只为兼容既有构建脚本传参；2.0.0 仅有 qml 轨道。
set(KVM_UI_BACKEND "qml" CACHE STRING "UI backend (2.0.0: qml only; kept for script compatibility)")
if(NOT KVM_UI_BACKEND STREQUAL "qml")
    message(WARNING "KVM_UI_BACKEND=${KVM_UI_BACKEND} ignored: 2.0.0 ships QML backend only")
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Test DBus LinguistTools Xml Concurrent Network)
find_package(Dtk6 REQUIRED COMPONENTS Core Gui Declarative)
message(STATUS "KVM_UI_BACKEND=qml (2.0.0 single backend)")

find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBVIRT REQUIRED IMPORTED_TARGET libvirt)
pkg_check_modules(LIBOSINFO REQUIRED IMPORTED_TARGET libosinfo-1.0)

# 2.0.0 P7：内嵌 SPICE 控制台默认 ON（P6 已 QML 化）。
# 开发包缺失不再阻断配置：会话层按 KVM_HAVE_SPICE_GLIB 降级为明确提示，
# QML 控制台骨架/门控仍可离屏验证；真机画面需 spice-client-glib-2.0-dev。
option(KVM_BUILTIN_CONSOLE "Build built-in SPICE console (optional spice-client-glib-2.0)" ON)
option(KVM_REQUIRE_SPICE "Fail configure when built-in console is ON but spice-client-glib-2.0 is missing" OFF)
if(KVM_BUILTIN_CONSOLE)
    add_compile_definitions(KVM_BUILTIN_CONSOLE=1)
    # P6：SPICE 开发包缺失时不再硬失败——QML 控制台对象树/门控仍可离屏验证，
    # 会话层降级为明确错误提示；真机画面需要 spice-client-glib-2.0 开发包。
    pkg_check_modules(SPICE IMPORTED_TARGET spice-client-glib-2.0)
    if(SPICE_FOUND)
        add_compile_definitions(KVM_HAVE_SPICE_GLIB=1)
        message(STATUS "SPICE glib found: built-in QML console enabled")
    elseif(KVM_REQUIRE_SPICE)
        message(FATAL_ERROR
            "spice-client-glib-2.0 not found, but KVM_REQUIRE_SPICE=ON. "
            "Install libspice-client-glib-2.0-dev (runtime package libspice-client-glib-2.0-8 is not enough) "
            "or pass -DKVM_REQUIRE_SPICE=OFF for an external-only development build.")
    else()
        message(WARNING "spice-client-glib-2.0 not found: QML console runs in fallback mode (external virt-viewer recommended)")
    endif()
endif()

# 2.0.0 P1：纯逻辑核心库（base + console 纯逻辑），供 QML 后端控制器复用。
# 独立静态库，widgets 后端不链接它，故 1.4.1 构建行为零变化。
add_subdirectory(src/core)

add_subdirectory(src)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
