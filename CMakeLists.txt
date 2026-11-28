cmake_minimum_required(VERSION 3.16)

project(kvm-assistant
    VERSION 0.5.0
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

# appId 单一来源：desktop basename / DConfig meta 目录 / configId / 单实例 key 全部由此派生。
# 占位值，M4 上架前替换为真实域名（同时须重命名 resources/desktop 下的 .desktop 文件）。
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
