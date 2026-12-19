# 2.0.0 P7：QML 为唯一 UI 后端（旧 Widgets 层 src/ui/ + main.cpp + Widget 控制台承载已删除）。
# 纯逻辑核心库 kvm-assistant-core（src/core）保留：base + console 纯逻辑，零 Widgets 依赖。
# 可执行名保持 kvm-assistant，匹配 desktop 的 Exec=kvm-assistant / man page / polkit 契约。

set(VIEW_SOURCES
    view/shellstate.cpp
    view/shellstate.h
    view/powermodel.cpp
    view/powermodel.h
    view/i18ncontroller.cpp
    view/i18ncontroller.h
    view/settingscontroller.cpp
    view/settingscontroller.h
    view/vmlistmodel.cpp
    view/vmlistmodel.h
    view/vmcontroller.cpp
    view/vmcontroller.h
    view/configtransaction.cpp
    view/configtransaction.h
    view/configcontroller.cpp
    view/configcontroller.h
    view/snapshotcontroller.cpp
    view/snapshotcontroller.h
    view/storagecontroller.cpp
    view/storagecontroller.h
    view/isocontroller.cpp
    view/isocontroller.h
    view/envcontroller.cpp
    view/envcontroller.h
    view/wizardcontroller.cpp
    view/wizardcontroller.h
    view/spicedisplaysession.cpp
    view/spicedisplaysession.h
    view/spicedisplayitem.cpp
    view/spicedisplayitem.h
    view/consolecontroller.cpp
    view/consolecontroller.h
    view/appcontroller.cpp
    view/appcontroller.h
)

# zh_CN.ts -> qm（.qm 落在 build/src/translations，便于未安装时从构建目录验证翻译）。
set(TS_FILES
    ${CMAKE_SOURCE_DIR}/translations/kvm-assistant_zh_CN.ts
)
set_source_files_properties(${TS_FILES} PROPERTIES
    OUTPUT_LOCATION ${CMAKE_CURRENT_BINARY_DIR}/translations
)
qt6_add_translation(QM_FILES ${TS_FILES})

# en.ts -> en.qm（configure 阶段 lrelease，规避部分 Qt6 版本 qt6_add_translation 不产出可依赖 target）。
if(EXISTS /usr/lib/qt6/bin/lrelease)
    set(KVM_LRELEASE /usr/lib/qt6/bin/lrelease)
else()
    find_program(KVM_LRELEASE NAMES lrelease)
endif()
set(EN_TS ${CMAKE_SOURCE_DIR}/translations/kvm-assistant_en.ts)
set(EN_QM ${CMAKE_CURRENT_BINARY_DIR}/translations/kvm-assistant_en.qm)
if(KVM_LRELEASE AND EXISTS ${EN_TS})
    execute_process(
        COMMAND ${KVM_LRELEASE} ${EN_TS} -qm ${EN_QM}
        RESULT_VARIABLE _en_lrelease_rc
        OUTPUT_QUIET ERROR_QUIET)
    if(NOT _en_lrelease_rc EQUAL 0)
        message(WARNING "en.ts lrelease failed rc=${_en_lrelease_rc}")
    endif()
endif()

# .qrc 需经 qt6_add_resources 生成源码再编入（仅列为源文件不会触发 RCC）。
qt6_add_resources(QML_QRC_SOURCES qml/qml.qrc)

qt_add_executable(${PROJECT_NAME}
    main_qml.cpp
    ${VIEW_SOURCES}
    ${QML_QRC_SOURCES}
    ${QM_FILES}
)

# SPICE 完整路径：glib 主循环桥接实现（头文件纯 Qt，会话层在 KVM_HAVE_SPICE_GLIB 下引用）。
if(SPICE_FOUND)
    target_sources(${PROJECT_NAME} PRIVATE console/glibeventbridge.cpp)
endif()

target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(${PROJECT_NAME} PRIVATE
    KVM_QM_DIR="${CMAKE_CURRENT_BINARY_DIR}/translations")
target_link_libraries(${PROJECT_NAME} PRIVATE
    kvm-assistant-core
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
    Dtk6::Core Dtk6::Gui Dtk6::Declarative
    PkgConfig::LIBVIRT PkgConfig::LIBOSINFO
)
if(SPICE_FOUND)
    target_link_libraries(${PROJECT_NAME} PRIVATE PkgConfig::SPICE)
endif()

install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ${QM_FILES} DESTINATION ${CMAKE_INSTALL_DATADIR}/kvm-assistant/translations)
install(FILES ${EN_QM} DESTINATION ${CMAKE_INSTALL_DATADIR}/kvm-assistant/translations OPTIONAL)
install(FILES ${CMAKE_SOURCE_DIR}/resources/desktop/${KVM_ASSISTANT_APP_ID}.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES ${CMAKE_SOURCE_DIR}/resources/config/${KVM_ASSISTANT_APP_ID}.settings.json
        DESTINATION ${CMAKE_INSTALL_DATADIR}/dsg/configs/${KVM_ASSISTANT_APP_ID})
# 应用图标：hicolor 供 desktop/启动器，DCI 亮暗双态供 DTK（/usr/share/dsg/icons）。
install(FILES ${CMAKE_SOURCE_DIR}/resources/icons/${KVM_ASSISTANT_APP_ID}.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES ${CMAKE_SOURCE_DIR}/resources/icons/hicolor/48x48/apps/${KVM_ASSISTANT_APP_ID}.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/48x48/apps)
install(FILES ${CMAKE_SOURCE_DIR}/resources/icons/hicolor/64x64/apps/${KVM_ASSISTANT_APP_ID}.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/64x64/apps)
install(FILES ${CMAKE_SOURCE_DIR}/resources/icons/hicolor/128x128/apps/${KVM_ASSISTANT_APP_ID}.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/128x128/apps)
install(FILES ${CMAKE_SOURCE_DIR}/resources/icons/${KVM_ASSISTANT_APP_ID}.dci
        DESTINATION ${CMAKE_INSTALL_DATADIR}/dsg/icons)
install(FILES ${CMAKE_SOURCE_DIR}/resources/man/kvm-assistant.1
        DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)

# M1-③ 特权助手：安全判定层为静态库，helper 进程与单测共用，避免判定逻辑两份漂移。
add_library(kvm-assistant-helperguard STATIC
    helper/helperguard.cpp
    helper/helperguard.h
    base/mirrorlogic.cpp
    base/mirrorlogic.h
    base/prefetchlogic.cpp
    base/prefetchlogic.h
)
target_include_directories(kvm-assistant-helperguard PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kvm-assistant-helperguard PUBLIC Qt6::Core)

add_executable(kvm-assistant-setup-helper
    helper/setup_helper.cpp
)
# 安装后的运行时文件名须与 HelperClient::defaultHelperPath() 及 polkit policy 的 exec.path
# 完全一致（/usr/lib/kvm-assistant/setup-helper），否则 pkexec 找不到二进制、授权规则不命中。
set_target_properties(kvm-assistant-setup-helper PROPERTIES OUTPUT_NAME setup-helper)
target_link_libraries(kvm-assistant-setup-helper PRIVATE kvm-assistant-helperguard)

install(TARGETS kvm-assistant-setup-helper RUNTIME DESTINATION lib/${PROJECT_NAME})
install(FILES ${CMAKE_SOURCE_DIR}/resources/polkit/org.kvmassistant.setup-helper.policy
        DESTINATION ${CMAKE_INSTALL_DATADIR}/polkit-1/actions)
