set(PROJECT_SOURCES
    main.cpp
    base/appconfig.cpp
    base/uitokens.cpp
    base/uitokens.h
    base/appconfig.h
    base/envdetector.cpp
    base/envdetector.h
    base/packagekitservice.cpp
    base/packagekitservice.h
    base/prefetchlogic.cpp
    base/prefetchlogic.h
    base/versioninfo.cpp
    base/versioninfo.h
    base/helperclient.cpp
    base/helperclient.h
    base/setupstate.cpp
    base/setupstate.h
    base/setuporchestrator.cpp
    base/setuporchestrator.h
    base/repairplan.cpp
    base/repairplan.h
    base/xmlbuilder.cpp
    base/xmlbuilder.h
    base/capabilitytable.cpp
    base/capabilitytable.h
    base/viewerlauncher.cpp
    base/viewersession.cpp
    base/viewersession.h
    base/viewerlauncher.h
    base/sharelogic.cpp
    base/sharelogic.h
    base/wizardlogic.cpp
    base/wizardlogic.h
    base/vmstate.cpp
    base/vmstate.h
    base/vmorganization.cpp
    base/vmorganization.h
    base/libvirttypes.cpp
    base/libvirttypes.h
    base/libvirtreader.cpp
    base/libvirtreader.h
    base/libvirtwriter.cpp
    base/libvirtwriter.h
    base/osidentity.cpp
    base/osidentity.h
    base/libvirtworker.cpp
    base/libvirtworker.h
    base/libvirtservice.cpp
    base/libvirtservice.h
    base/snapshotlogic.cpp
    base/snapshotlogic.h
    base/domaincopy.cpp
    base/domaincopy.h
    base/vmconfiglogic.cpp
    base/vmconfiglogic.h
    base/isolibrary.cpp
    base/isolibrary.h
    base/exportlogic.h
    base/importlogic.h
    base/clonelogic.h
    base/errorl10n.cpp
    base/errorl10n.h
    base/poolpolicy.cpp
    base/poolpolicy.h
    base/envmanagerlogic.cpp
    base/envmanagerlogic.h
    base/mirrorlogic.cpp
    base/mirrorlogic.h
    base/mirrorprobe.cpp
    base/mirrorprobe.h
    base/downloadlogic.cpp
    base/downloadlogic.h
    base/aria2client.cpp
    base/aria2client.h
    base/aria2engine.cpp
    base/aria2engine.h
    base/isodownloader.cpp
    base/isodownloader.h
    ui/configtransaction.cpp
    ui/configtransaction.h
    ui/configgrid.cpp
    ui/configgrid.h
    ui/vmlistmodel.cpp
    ui/vmlistmodel.h
    ui/vmlistpage.cpp
    ui/vmlistpage.h
    ui/vmconfigdialog.cpp
    ui/vmconfigdialog.h
    ui/viewertabbar.cpp
    ui/viewertabbar.h
    ui/statebadgedelegate.cpp
    ui/vmrowdelegate.cpp
    ui/vmrowdelegate.h
    ui/statebadgedelegate.h
    ui/vmdetailpage.cpp
    ui/vmdetailpage.h
    ui/storagepage.cpp
    ui/storagepage.h
    ui/isolibrarypage.cpp
    ui/isolibrarypage.h
    ui/envmanagerpage.cpp
    ui/envmanagerpage.h
    ui/elidelabel.h
    ui/settingsdialog.cpp
    ui/settingsdialog.h
    ui/wizard/createwizard.cpp
    ui/wizard/createwizard.h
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
    Qt6::Xml
    Qt6::Concurrent
    Qt6::Network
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

# 安装规则就位，但本会话不执行（无 root）；真实安装/提权实测随 M4 打包 + 测试 VM。
install(TARGETS kvm-assistant-setup-helper RUNTIME DESTINATION lib/${PROJECT_NAME})
install(FILES ${CMAKE_SOURCE_DIR}/resources/polkit/org.kvmassistant.setup-helper.policy
        DESTINATION ${CMAKE_INSTALL_DATADIR}/polkit-1/actions)
