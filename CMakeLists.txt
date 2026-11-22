cmake_minimum_required(VERSION 3.16)

project(kvm-assistant
    VERSION 0.1.0
    DESCRIPTION "KVM assistant for deepin 25"
    HOMEPAGE_URL "https://github.com/kvmassistant/kvm-assistant"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# DTK6 / Qt6
find_package(QT NAMES Qt6 REQUIRED COMPONENTS Core Gui Widgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Gui Widgets)
find_package(Dtk6 REQUIRED COMPONENTS Core Gui Widget)

# libvirt / libosinfo（C API，通过 pkg-config）
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBVIRT REQUIRED IMPORTED_TARGET libvirt)
pkg_check_modules(LIBOSINFO REQUIRED IMPORTED_TARGET libosinfo-1.0)

add_subdirectory(src)

if(BUILD_TESTING)
    enable_testing()
    add_subdirectory(tests)
endif()
