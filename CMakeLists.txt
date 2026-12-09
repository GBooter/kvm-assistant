cmake_minimum_required(VERSION 3.16)

project(kvm-assistant
    VERSION 1.2.3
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

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets DBus LinguistTools Xml Concurrent Network)
find_package(Dtk6 REQUIRED COMPONENTS Core Gui Widget)

find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBVIRT REQUIRED IMPORTED_TARGET libvirt)
pkg_check_modules(LIBOSINFO REQUIRED IMPORTED_TARGET libosinfo-1.0)

add_subdirectory(src)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
