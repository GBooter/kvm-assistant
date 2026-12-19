cmake_minimum_required(VERSION 3.16)
project(spice_qt_bridge_spike LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SPICE REQUIRED spice-client-glib-2.0)

add_executable(spice-qt-spike main.cpp)

target_include_directories(spice-qt-spike PRIVATE ${SPICE_INCLUDE_DIRS})
target_compile_options(spice-qt-spike PRIVATE ${SPICE_CFLAGS_OTHER})
target_link_directories(spice-qt-spike PRIVATE ${SPICE_LIBRARY_DIRS})
target_link_libraries(spice-qt-spike PRIVATE Qt6::Widgets ${SPICE_LIBRARIES})
