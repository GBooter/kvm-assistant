set(PROJECT_SOURCES
    main.cpp
)

add_executable(${PROJECT_NAME} ${PROJECT_SOURCES})

target_link_libraries(${PROJECT_NAME} PRIVATE
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Widgets
    Dtk6::Core
    Dtk6::Gui
    Dtk6::Widget
    PkgConfig::LIBVIRT
    PkgConfig::LIBOSINFO
)

install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION bin)
