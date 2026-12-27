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
    view/networkcontroller.cpp
    view/networkcontroller.h
    view/systemfiledialog.cpp
    view/systemfiledialog.h
    view/snapshotcontroller.cpp
    view/snapshotcontroller.h
    view/storagecontroller.cpp
    view/storagecontroller.h
    view/systemtheme.cpp
    view/systemtheme.h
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
    view/serialconsolecontroller.cpp
    view/serialconsolecontroller.h
    view/viewerinstallcontroller.cpp
    view/viewerinstallcontroller.h
    view/appcontroller.cpp
    view/appcontroller.h
)

# 中文源文案直接作为 zh_CN 展示（QML qsTr 源字符串为中文），不再编译旧 Widgets 时代的 zh_CN.ts。
# en.ts -> en.qm：lrelease 失败视为配置错误，避免静默安装出缺英文翻译的界面。
if(EXISTS /usr/lib/qt6/bin/lrelease)
    set(KVM_LRELEASE /usr/lib/qt6/bin/lrelease)
else()
    find_program(KVM_LRELEASE NAMES lrelease)
endif()
if(NOT KVM_LRELEASE)
    message(FATAL_ERROR "lrelease not found; install qt6-l10n-tools")
endif()
set(EN_TS ${CMAKE_SOURCE_DIR}/translations/kvm-assistant_en.ts)
if(NOT EXISTS ${EN_TS})
    message(FATAL_ERROR "missing English translation source: ${EN_TS}")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${EN_TS})
set(EN_QM ${CMAKE_CURRENT_BINARY_DIR}/translations/kvm-assistant_en.qm)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/translations)
execute_process(
    COMMAND ${KVM_LRELEASE} ${EN_TS} -qm ${EN_QM}
    RESULT_VARIABLE _en_lrelease_rc
    OUTPUT_QUIET ERROR_QUIET)
if(NOT _en_lrelease_rc EQUAL 0)
    message(FATAL_ERROR "en.ts lrelease failed rc=${_en_lrelease_rc}")
endif()

# .qrc 需经 qt6_add_resources 生成源码再编入（仅列为源文件不会触发 RCC）。
qt6_add_resources(QML_QRC_SOURCES qml/qml.qrc)

qt_add_executable(${PROJECT_NAME}
    main_qml.cpp
    ${VIEW_SOURCES}
    ${QML_QRC_SOURCES}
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
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus Qt6::Network
    Dtk6::Core Dtk6::Gui Dtk6::Declarative
    PkgConfig::LIBVIRT PkgConfig::LIBOSINFO
)
if(SPICE_FOUND)
    target_link_libraries(${PROJECT_NAME} PRIVATE PkgConfig::SPICE)
endif()

install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ${EN_QM} DESTINATION ${CMAKE_INSTALL_DATADIR}/kvm-assistant/translations)
install(FILES ${CMAKE_SOURCE_DIR}/resources/desktop/${KVM_ASSISTANT_APP_ID}.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES ${CMAKE_SOURCE_DIR}/resources/config/${KVM_ASSISTANT_APP_ID}.settings.json
        DESTINATION ${CMAKE_INSTALL_DATADIR}/dsg/configs/${KVM_ASSISTANT_APP_ID})
# 应用图标：插画源为位图，hicolor 按多尺寸 PNG 安装供 desktop/启动器，DCI 供 DTK（/usr/share/dsg/icons）。
install(FILES ${CMAKE_SOURCE_DIR}/resources/icons/hicolor/48x48/apps/${KVM_ASSISTANT_APP_ID}.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/48x48/apps)
install(FILES ${CMAKE_SOURCE_DIR}/resources/icons/hicolor/64x64/apps/${KVM_ASSISTANT_APP_ID}.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/64x64/apps)
install(FILES ${CMAKE_SOURCE_DIR}/resources/icons/hicolor/128x128/apps/${KVM_ASSISTANT_APP_ID}.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/128x128/apps)
install(FILES ${CMAKE_SOURCE_DIR}/resources/icons/hicolor/256x256/apps/${KVM_ASSISTANT_APP_ID}.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps)
install(FILES ${CMAKE_SOURCE_DIR}/resources/icons/hicolor/512x512/apps/${KVM_ASSISTANT_APP_ID}.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/512x512/apps)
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
