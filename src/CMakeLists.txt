set(PROJECT_SOURCES
    main.cpp
    base/appconfig.cpp
    base/appconfig.h
    base/envdetector.cpp
    base/envdetector.h
    base/packagekitservice.cpp
    base/packagekitservice.h
    ui/mainwindow.cpp
    ui/mainwindow.h
)

set(TS_FILES
    ${CMAKE_SOURCE_DIR}/translations/kvm-assistant_zh_CN.ts
)

# .qm 落在 build/src/translations，便于未安装时直接从构建目录运行验证翻译。
set_source_files_properties(${TS_FILES} PROPERTIES
    OUTPUT_LOCATION ${CMAKE_CURRENT_BINARY_DIR}/translations
)
qt6_add_translation(QM_FILES ${TS_FILES})

add_executable(${PROJECT_NAME} ${PROJECT_SOURCES} ${QM_FILES})

target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(${PROJECT_NAME} PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::DBus
    Dtk6::Core
    Dtk6::Gui
    Dtk6::Widget
    PkgConfig::LIBVIRT
    PkgConfig::LIBOSINFO
)

install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ${QM_FILES} DESTINATION ${CMAKE_INSTALL_DATADIR}/kvm-assistant/translations)
install(FILES ${CMAKE_SOURCE_DIR}/resources/desktop/${KVM_ASSISTANT_APP_ID}.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES ${CMAKE_SOURCE_DIR}/resources/config/${KVM_ASSISTANT_APP_ID}.settings.json
        DESTINATION ${CMAKE_INSTALL_DATADIR}/dsg/configs/${KVM_ASSISTANT_APP_ID})
