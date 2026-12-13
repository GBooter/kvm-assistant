# 断言式单元测试。每个测试对应验收矩阵中的单元层 T-xx 证据路径。
# 断言用显式 check 而非 Q_ASSERT，保证 Release 构建（QT_NO_DEBUG）下依然生效。

add_executable(kvm-assistant-test-appconfig
    test_appconfig.cpp
    ${CMAKE_SOURCE_DIR}/src/base/appconfig.cpp
)
target_include_directories(kvm-assistant-test-appconfig PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-appconfig PRIVATE
    Qt6::Core
    Dtk6::Core
)
add_test(NAME appconfig COMMAND kvm-assistant-test-appconfig)

add_executable(kvm-assistant-test-vmorganization
    test_vmorganization.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmorganization.cpp
)
target_include_directories(kvm-assistant-test-vmorganization PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-vmorganization PRIVATE Qt6::Core)
add_test(NAME vmorganization COMMAND kvm-assistant-test-vmorganization)

add_executable(kvm-assistant-test-settingslogic
    test_settingslogic.cpp
)
target_include_directories(kvm-assistant-test-settingslogic PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-settingslogic PRIVATE Qt6::Core)
add_test(NAME settingslogic COMMAND kvm-assistant-test-settingslogic)

add_executable(kvm-assistant-test-envdetector
    test_envdetector.cpp
    ${CMAKE_SOURCE_DIR}/src/base/envdetector.cpp
)
target_include_directories(kvm-assistant-test-envdetector PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-envdetector PRIVATE
    Qt6::Core
    PkgConfig::LIBVIRT
)
add_test(NAME envdetector COMMAND kvm-assistant-test-envdetector)

add_executable(kvm-assistant-test-packagekitservice
    test_packagekitservice.cpp
    ${CMAKE_SOURCE_DIR}/src/base/packagekitservice.cpp
    ${CMAKE_SOURCE_DIR}/src/base/envdetector.cpp
)
target_include_directories(kvm-assistant-test-packagekitservice PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-packagekitservice PRIVATE
    Qt6::Core
    Qt6::DBus
    PkgConfig::LIBVIRT
)
add_test(NAME packagekitservice COMMAND kvm-assistant-test-packagekitservice)

add_executable(kvm-assistant-test-helper
    test_helper.cpp
    ${CMAKE_SOURCE_DIR}/src/base/helperclient.cpp
)
target_include_directories(kvm-assistant-test-helper PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-helper PRIVATE
    Qt6::Core
    kvm-assistant-helperguard
)
add_test(NAME helper COMMAND kvm-assistant-test-helper)

add_executable(kvm-assistant-test-orchestrator
    test_orchestrator.cpp
    ${CMAKE_SOURCE_DIR}/src/base/setupstate.cpp
    ${CMAKE_SOURCE_DIR}/src/base/repairplan.cpp
    ${CMAKE_SOURCE_DIR}/src/base/envdetector.cpp
)
target_include_directories(kvm-assistant-test-orchestrator PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-orchestrator PRIVATE
    Qt6::Core
    PkgConfig::LIBVIRT
)
add_test(NAME orchestrator COMMAND kvm-assistant-test-orchestrator)

add_executable(kvm-assistant-test-xmlbuilder
    test_xmlbuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/base/xmlbuilder.cpp
)
target_include_directories(kvm-assistant-test-xmlbuilder PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-xmlbuilder PRIVATE Qt6::Core)
add_test(NAME xmlbuilder COMMAND kvm-assistant-test-xmlbuilder)

add_executable(kvm-assistant-test-capabilitytable
    test_capabilitytable.cpp
    ${CMAKE_SOURCE_DIR}/src/base/capabilitytable.cpp
)
target_include_directories(kvm-assistant-test-capabilitytable PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-capabilitytable PRIVATE Qt6::Core)
add_test(NAME capabilitytable COMMAND kvm-assistant-test-capabilitytable)

add_executable(kvm-assistant-test-viewerlauncher
    test_viewerlauncher.cpp
    ${CMAKE_SOURCE_DIR}/src/base/viewerlauncher.cpp
)
target_include_directories(kvm-assistant-test-viewerlauncher PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-viewerlauncher PRIVATE Qt6::Core)
add_test(NAME viewerlauncher COMMAND kvm-assistant-test-viewerlauncher)

add_executable(kvm-assistant-test-viewersession
    test_viewersession.cpp
    ${CMAKE_SOURCE_DIR}/src/base/viewersession.cpp
    ${CMAKE_SOURCE_DIR}/src/base/viewerlauncher.cpp
)
target_include_directories(kvm-assistant-test-viewersession PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-viewersession PRIVATE Qt6::Core Qt6::Gui)
add_test(NAME viewersession COMMAND kvm-assistant-test-viewersession)

add_executable(kvm-assistant-test-uitokens
    test_uitokens.cpp
    ${CMAKE_SOURCE_DIR}/src/base/uitokens.cpp
)
target_include_directories(kvm-assistant-test-uitokens PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-uitokens PRIVATE Qt6::Core)
add_test(NAME uitokens COMMAND kvm-assistant-test-uitokens)

add_executable(kvm-assistant-test-startup-sequence
    test_startup_sequence.cpp
)
target_include_directories(kvm-assistant-test-startup-sequence PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-startup-sequence PRIVATE Qt6::Core)
add_test(NAME startup-sequence COMMAND kvm-assistant-test-startup-sequence)

add_executable(kvm-assistant-test-storage-iso-view
    test_storage_iso_view.cpp
)
target_include_directories(kvm-assistant-test-storage-iso-view PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-storage-iso-view PRIVATE Qt6::Core)
add_test(NAME storage-iso-view COMMAND kvm-assistant-test-storage-iso-view)

add_executable(kvm-assistant-test-sharelogic
    test_sharelogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/sharelogic.cpp
)
target_include_directories(kvm-assistant-test-sharelogic PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-sharelogic PRIVATE Qt6::Core Qt6::Network)
add_test(NAME sharelogic COMMAND kvm-assistant-test-sharelogic)

add_executable(kvm-assistant-test-wizardlogic
    test_wizardlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/wizardlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/xmlbuilder.cpp
)
target_include_directories(kvm-assistant-test-wizardlogic PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-wizardlogic PRIVATE Qt6::Core)
add_test(NAME wizardlogic COMMAND kvm-assistant-test-wizardlogic)

add_executable(kvm-assistant-test-vmstate
    test_vmstate.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmstate.cpp
)
target_include_directories(kvm-assistant-test-vmstate PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-vmstate PRIVATE Qt6::Core)
add_test(NAME vmstate COMMAND kvm-assistant-test-vmstate)

add_executable(kvm-assistant-test-libvirtmapping
    test_libvirtmapping.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirttypes.cpp
)
target_include_directories(kvm-assistant-test-libvirtmapping PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-libvirtmapping PRIVATE Qt6::Core)
add_test(NAME libvirtmapping COMMAND kvm-assistant-test-libvirtmapping)

add_executable(kvm-assistant-test-libvirtreader
    test_libvirtreader.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtreader.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirttypes.cpp
)
target_include_directories(kvm-assistant-test-libvirtreader PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-libvirtreader PRIVATE
    Qt6::Core
    PkgConfig::LIBVIRT
)
add_test(NAME libvirtreader COMMAND kvm-assistant-test-libvirtreader)
set_tests_properties(libvirtreader PROPERTIES TIMEOUT 30)

add_executable(kvm-assistant-test-vmlistmodel
    test_vmlistmodel.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/vmlistmodel.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirttypes.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmstate.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmorganization.cpp
)
target_include_directories(kvm-assistant-test-vmlistmodel PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-vmlistmodel PRIVATE Qt6::Core)
add_test(NAME vmlistmodel COMMAND kvm-assistant-test-vmlistmodel)

add_executable(kvm-assistant-test-libvirtservice
    test_libvirtservice.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtservice.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtworker.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtreader.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtwriter.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirttypes.cpp
    ${CMAKE_SOURCE_DIR}/src/base/xmlbuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/base/snapshotlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/domaincopy.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmconfiglogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/isolibrary.cpp
)
target_include_directories(kvm-assistant-test-libvirtservice PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-libvirtservice PRIVATE
    Qt6::Core
    Qt6::Xml
    PkgConfig::LIBVIRT
)
add_test(NAME libvirtservice COMMAND kvm-assistant-test-libvirtservice)
set_tests_properties(libvirtservice PROPERTIES TIMEOUT 30)

add_executable(kvm-assistant-test-libvirtwriter
    test_libvirtwriter.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtwriter.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtreader.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirttypes.cpp
    ${CMAKE_SOURCE_DIR}/src/base/xmlbuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/base/snapshotlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/domaincopy.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmconfiglogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/isolibrary.cpp
)
target_include_directories(kvm-assistant-test-libvirtwriter PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-libvirtwriter PRIVATE
    Qt6::Core
    Qt6::Xml
    PkgConfig::LIBVIRT
)
add_test(NAME libvirtwriter COMMAND kvm-assistant-test-libvirtwriter)

add_executable(kvm-assistant-test-libvirtwrite
    test_libvirtwrite.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtwriter.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtreader.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirttypes.cpp
    ${CMAKE_SOURCE_DIR}/src/base/xmlbuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/base/snapshotlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/domaincopy.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmconfiglogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/isolibrary.cpp
)
target_include_directories(kvm-assistant-test-libvirtwrite PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-libvirtwrite PRIVATE
    Qt6::Core
    Qt6::Xml
    PkgConfig::LIBVIRT
)
add_test(NAME libvirtwrite COMMAND kvm-assistant-test-libvirtwrite)
set_tests_properties(libvirtwrite PROPERTIES TIMEOUT 180)

add_executable(kvm-assistant-test-osidentity
    test_osidentity.cpp
    ${CMAKE_SOURCE_DIR}/src/base/osidentity.cpp
    ${CMAKE_SOURCE_DIR}/src/base/xmlbuilder.cpp
)
target_include_directories(kvm-assistant-test-osidentity PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-osidentity PRIVATE
    Qt6::Core
    PkgConfig::LIBOSINFO
)
add_test(NAME osidentity COMMAND kvm-assistant-test-osidentity)

add_executable(kvm-assistant-test-createwizard
    test_createwizard.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/wizard/createwizard.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtservice.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtworker.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtreader.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtwriter.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirttypes.cpp
    ${CMAKE_SOURCE_DIR}/src/base/xmlbuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/base/osidentity.cpp
    ${CMAKE_SOURCE_DIR}/src/base/viewerlauncher.cpp
    ${CMAKE_SOURCE_DIR}/src/base/uitokens.cpp
    ${CMAKE_SOURCE_DIR}/src/base/wizardlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmstate.cpp
    ${CMAKE_SOURCE_DIR}/src/base/snapshotlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/domaincopy.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmconfiglogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/isolibrary.cpp
    ${CMAKE_SOURCE_DIR}/src/base/appconfig.cpp
)
target_include_directories(kvm-assistant-test-createwizard PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-createwizard PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Xml
    Dtk6::Core
    PkgConfig::LIBVIRT
    PkgConfig::LIBOSINFO
)
add_test(NAME createwizard COMMAND kvm-assistant-test-createwizard)
set_tests_properties(createwizard PROPERTIES
    TIMEOUT 20
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

# ---- M3a-D1/D2 新增测试 ----

add_executable(kvm-assistant-test-snapshotlogic
    test_snapshotlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/snapshotlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirttypes.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmstate.cpp
)
target_include_directories(kvm-assistant-test-snapshotlogic PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-snapshotlogic PRIVATE Qt6::Core)
add_test(NAME snapshotlogic COMMAND kvm-assistant-test-snapshotlogic)

add_executable(kvm-assistant-test-configtransaction
    test_configtransaction.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/configtransaction.cpp
)
target_include_directories(kvm-assistant-test-configtransaction PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-configtransaction PRIVATE Qt6::Core)
add_test(NAME configtransaction COMMAND kvm-assistant-test-configtransaction)

add_executable(kvm-assistant-test-poolpolicy
    test_poolpolicy.cpp
    ${CMAKE_SOURCE_DIR}/src/base/poolpolicy.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirttypes.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmstate.cpp
)
target_include_directories(kvm-assistant-test-poolpolicy PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-poolpolicy PRIVATE Qt6::Core)
add_test(NAME poolpolicy COMMAND kvm-assistant-test-poolpolicy)

# ---- M1-⑦a 环境管家展示层 ----
add_executable(kvm-assistant-test-envmanagerlogic
    test_envmanagerlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/envmanagerlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/envdetector.cpp
)
target_include_directories(kvm-assistant-test-envmanagerlogic PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-envmanagerlogic PRIVATE
    Qt6::Core
    PkgConfig::LIBVIRT
)
add_test(NAME envmanagerlogic COMMAND kvm-assistant-test-envmanagerlogic)

add_executable(kvm-assistant-test-snapshotwrite
    test_snapshotwrite.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtwriter.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtreader.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirttypes.cpp
    ${CMAKE_SOURCE_DIR}/src/base/xmlbuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/base/snapshotlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/domaincopy.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmconfiglogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/isolibrary.cpp
    ${CMAKE_SOURCE_DIR}/src/base/poolpolicy.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmstate.cpp
)
target_include_directories(kvm-assistant-test-snapshotwrite PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-snapshotwrite PRIVATE
    Qt6::Core
    Qt6::Xml
    PkgConfig::LIBVIRT
)
add_test(NAME snapshotwrite COMMAND kvm-assistant-test-snapshotwrite)
set_tests_properties(snapshotwrite PROPERTIES TIMEOUT 180)

add_executable(kvm-assistant-test-resize
    test_resize.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtwriter.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtreader.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirttypes.cpp
    ${CMAKE_SOURCE_DIR}/src/base/xmlbuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/base/snapshotlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/domaincopy.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmconfiglogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/isolibrary.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmstate.cpp
)
target_include_directories(kvm-assistant-test-resize PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-resize PRIVATE
    Qt6::Core
    Qt6::Xml
    PkgConfig::LIBVIRT
)
add_test(NAME resize COMMAND kvm-assistant-test-resize)
set_tests_properties(resize PROPERTIES TIMEOUT 180)

add_executable(kvm-assistant-test-domaincopy
    test_domaincopy.cpp
    ${CMAKE_SOURCE_DIR}/src/base/domaincopy.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmconfiglogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/isolibrary.cpp
    ${CMAKE_SOURCE_DIR}/src/base/xmlbuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirttypes.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmstate.cpp
)
target_include_directories(kvm-assistant-test-domaincopy PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-domaincopy PRIVATE
    Qt6::Core
    Qt6::Xml
)
add_test(NAME domaincopy COMMAND kvm-assistant-test-domaincopy)

add_executable(kvm-assistant-test-clone-migrate
    test_clone_migrate.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtwriter.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtreader.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirttypes.cpp
    ${CMAKE_SOURCE_DIR}/src/base/xmlbuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/base/snapshotlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/domaincopy.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmconfiglogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/isolibrary.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmstate.cpp
)
target_include_directories(kvm-assistant-test-clone-migrate PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-clone-migrate PRIVATE
    Qt6::Core
    Qt6::Xml
    PkgConfig::LIBVIRT
)
add_test(NAME clone-migrate COMMAND kvm-assistant-test-clone-migrate)
set_tests_properties(clone-migrate PROPERTIES TIMEOUT 300)

add_executable(kvm-assistant-test-vmconfiglogic
    test_vmconfiglogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmconfiglogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/isolibrary.cpp
    ${CMAKE_SOURCE_DIR}/src/base/domaincopy.cpp
    ${CMAKE_SOURCE_DIR}/src/base/xmlbuilder.cpp
)
target_include_directories(kvm-assistant-test-vmconfiglogic PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-vmconfiglogic PRIVATE
    Qt6::Core
    Qt6::Xml
)
add_test(NAME vmconfiglogic COMMAND kvm-assistant-test-vmconfiglogic)

add_executable(kvm-assistant-test-compute-network
    test_compute_network.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtwriter.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtreader.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirttypes.cpp
    ${CMAKE_SOURCE_DIR}/src/base/xmlbuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/base/snapshotlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/domaincopy.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmconfiglogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/isolibrary.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmstate.cpp
)
target_include_directories(kvm-assistant-test-compute-network PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-compute-network PRIVATE
    Qt6::Core
    Qt6::Xml
    PkgConfig::LIBVIRT
)
add_test(NAME compute-network COMMAND kvm-assistant-test-compute-network)
set_tests_properties(compute-network PROPERTIES TIMEOUT 180)

add_executable(kvm-assistant-test-isolibrary
    test_isolibrary.cpp
    ${CMAKE_SOURCE_DIR}/src/base/isolibrary.cpp
)
target_include_directories(kvm-assistant-test-isolibrary PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-isolibrary PRIVATE Qt6::Core)
add_test(NAME isolibrary COMMAND kvm-assistant-test-isolibrary)

# ---- M3a-⑩ 备份导出纯逻辑 ----
add_executable(kvm-assistant-test-exportlogic
    test_exportlogic.cpp
)
target_include_directories(kvm-assistant-test-exportlogic PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-exportlogic PRIVATE
    Qt6::Core
    Qt6::Xml
)
add_test(NAME exportlogic COMMAND kvm-assistant-test-exportlogic)

# ---- M3a-⑪ 导入恢复纯逻辑 ----
add_executable(kvm-assistant-test-importlogic
    test_importlogic.cpp
)
target_include_directories(kvm-assistant-test-importlogic PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-importlogic PRIVATE
    Qt6::Core
    Qt6::Xml
)
add_test(NAME importlogic COMMAND kvm-assistant-test-importlogic)

# ---- M3a-⑫ 链接克隆纯逻辑 ----
add_executable(kvm-assistant-test-clonelogic
    test_clonelogic.cpp
)
target_include_directories(kvm-assistant-test-clonelogic PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-clonelogic PRIVATE Qt6::Core)
add_test(NAME clonelogic COMMAND kvm-assistant-test-clonelogic)

# ---- M1-⑨ 版本检测与升级纯逻辑 ----
add_executable(kvm-assistant-test-versioninfo
    test_versioninfo.cpp
    ${CMAKE_SOURCE_DIR}/src/base/versioninfo.cpp
    ${CMAKE_SOURCE_DIR}/src/base/envdetector.cpp
)
target_include_directories(kvm-assistant-test-versioninfo PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-versioninfo PRIVATE
    Qt6::Core
    PkgConfig::LIBVIRT
)
add_test(NAME versioninfo COMMAND kvm-assistant-test-versioninfo)

add_executable(kvm-assistant-test-isoimport
    test_isoimport.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtwriter.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtreader.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirttypes.cpp
    ${CMAKE_SOURCE_DIR}/src/base/xmlbuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/base/snapshotlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/domaincopy.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmconfiglogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/isolibrary.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmstate.cpp
)
target_include_directories(kvm-assistant-test-isoimport PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-isoimport PRIVATE
    Qt6::Core
    Qt6::Xml
    PkgConfig::LIBVIRT
)
add_test(NAME isoimport COMMAND kvm-assistant-test-isoimport)
set_tests_properties(isoimport PROPERTIES TIMEOUT 180)

add_executable(kvm-assistant-test-errorl10n
    test_errorl10n.cpp
    ${CMAKE_SOURCE_DIR}/src/base/errorl10n.cpp
    ${CMAKE_SOURCE_DIR}/src/base/capabilitytable.cpp
)
target_include_directories(kvm-assistant-test-errorl10n PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-errorl10n PRIVATE Qt6::Core)
add_test(NAME errorl10n COMMAND kvm-assistant-test-errorl10n)

add_executable(kvm-assistant-test-nat
    test_nat.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtwriter.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtreader.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirttypes.cpp
    ${CMAKE_SOURCE_DIR}/src/base/xmlbuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/base/snapshotlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/domaincopy.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmconfiglogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/isolibrary.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmstate.cpp
)
target_include_directories(kvm-assistant-test-nat PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-nat PRIVATE
    Qt6::Core
    Qt6::Xml
    PkgConfig::LIBVIRT
)
add_test(NAME nat COMMAND kvm-assistant-test-nat)
set_tests_properties(nat PROPERTIES TIMEOUT 180)

# ---- M1-⑦e 网段选择纯逻辑 ----
add_executable(kvm-assistant-test-netlogic
    test_netlogic.cpp
)
target_include_directories(kvm-assistant-test-netlogic PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-netlogic PRIVATE Qt6::Core)
add_test(NAME netlogic COMMAND kvm-assistant-test-netlogic)

# ---- M1-⑭ 镜像择优纯逻辑 ----
add_executable(kvm-assistant-test-mirrorlogic
    test_mirrorlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/mirrorlogic.cpp
)
target_include_directories(kvm-assistant-test-mirrorlogic PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-mirrorlogic PRIVATE Qt6::Core)
add_test(NAME mirrorlogic COMMAND kvm-assistant-test-mirrorlogic)

# ---- ISO 库 URL 下载纯逻辑 ----
add_executable(kvm-assistant-test-downloadlogic
    test_downloadlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/downloadlogic.cpp
)
target_include_directories(kvm-assistant-test-downloadlogic PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-downloadlogic PRIVATE Qt6::Core)
add_test(NAME downloadlogic COMMAND kvm-assistant-test-downloadlogic)

# ---- M1-⑯ 安装前 deb 预取纯逻辑 ----
add_executable(kvm-assistant-test-prefetchlogic
    test_prefetchlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/prefetchlogic.cpp
)
target_include_directories(kvm-assistant-test-prefetchlogic PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-prefetchlogic PRIVATE Qt6::Core)
add_test(NAME prefetchlogic COMMAND kvm-assistant-test-prefetchlogic)

add_executable(kvm-assistant-test-ui-matrix
    test_ui_matrix.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/mainwindow.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/envmanagerpage.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/vmdetailpage.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/configgrid.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/vmlistpage.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/vmconfigdialog.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/vmlistmodel.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/statebadgedelegate.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/vmrowdelegate.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/configtransaction.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/isolibrarypage.cpp
    ${CMAKE_SOURCE_DIR}/src/base/isodownloader.cpp
    ${CMAKE_SOURCE_DIR}/src/base/downloadlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/aria2client.cpp
    ${CMAKE_SOURCE_DIR}/src/base/aria2engine.cpp
    ${CMAKE_SOURCE_DIR}/src/base/mirrorlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/mirrorprobe.cpp
    ${CMAKE_SOURCE_DIR}/src/base/mirrorprobe.h
    ${CMAKE_SOURCE_DIR}/src/base/envmanagerlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/envdetector.cpp
    ${CMAKE_SOURCE_DIR}/src/base/setuporchestrator.cpp
    ${CMAKE_SOURCE_DIR}/src/base/setupstate.cpp
    ${CMAKE_SOURCE_DIR}/src/base/repairplan.cpp
    ${CMAKE_SOURCE_DIR}/src/base/packagekitservice.cpp
    ${CMAKE_SOURCE_DIR}/src/base/versioninfo.cpp
    ${CMAKE_SOURCE_DIR}/src/base/helperclient.cpp
    ${CMAKE_SOURCE_DIR}/src/base/prefetchlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtservice.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtworker.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtreader.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtwriter.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirttypes.cpp
    ${CMAKE_SOURCE_DIR}/src/base/xmlbuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/base/capabilitytable.cpp
    ${CMAKE_SOURCE_DIR}/src/base/snapshotlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/domaincopy.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmconfiglogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/isolibrary.cpp
    ${CMAKE_SOURCE_DIR}/src/base/errorl10n.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmstate.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmorganization.cpp
    ${CMAKE_SOURCE_DIR}/src/base/appconfig.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/settingsdialog.cpp
    ${CMAKE_SOURCE_DIR}/src/base/uitokens.cpp
    ${CMAKE_SOURCE_DIR}/src/base/viewerlauncher.cpp
    ${CMAKE_SOURCE_DIR}/src/base/viewersession.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/viewertabbar.cpp
    ${CMAKE_SOURCE_DIR}/src/base/sharelogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/wizardlogic.cpp
)
target_include_directories(kvm-assistant-test-ui-matrix PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-ui-matrix PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Xml
    Qt6::DBus
    Qt6::Concurrent
    Qt6::Network
    Dtk6::Core
    Dtk6::Gui
    Dtk6::Widget
    PkgConfig::LIBVIRT
)
add_executable(kvm-assistant-theme-probe
    theme_probe.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/mainwindow.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/envmanagerpage.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/vmdetailpage.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/configgrid.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/vmlistpage.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/vmconfigdialog.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/vmlistmodel.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/statebadgedelegate.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/vmrowdelegate.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/configtransaction.cpp
    ${CMAKE_SOURCE_DIR}/src/base/mirrorlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/mirrorprobe.cpp
    ${CMAKE_SOURCE_DIR}/src/base/mirrorprobe.h
    ${CMAKE_SOURCE_DIR}/src/base/envmanagerlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/envdetector.cpp
    ${CMAKE_SOURCE_DIR}/src/base/setuporchestrator.cpp
    ${CMAKE_SOURCE_DIR}/src/base/setupstate.cpp
    ${CMAKE_SOURCE_DIR}/src/base/repairplan.cpp
    ${CMAKE_SOURCE_DIR}/src/base/packagekitservice.cpp
    ${CMAKE_SOURCE_DIR}/src/base/versioninfo.cpp
    ${CMAKE_SOURCE_DIR}/src/base/helperclient.cpp
    ${CMAKE_SOURCE_DIR}/src/base/prefetchlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtservice.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtworker.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtreader.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtwriter.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirttypes.cpp
    ${CMAKE_SOURCE_DIR}/src/base/xmlbuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/base/capabilitytable.cpp
    ${CMAKE_SOURCE_DIR}/src/base/snapshotlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/domaincopy.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmconfiglogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/isolibrary.cpp
    ${CMAKE_SOURCE_DIR}/src/base/errorl10n.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmstate.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmorganization.cpp
    ${CMAKE_SOURCE_DIR}/src/base/appconfig.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/settingsdialog.cpp
    ${CMAKE_SOURCE_DIR}/src/base/uitokens.cpp
    ${CMAKE_SOURCE_DIR}/src/base/viewerlauncher.cpp
    ${CMAKE_SOURCE_DIR}/src/base/viewersession.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/viewertabbar.cpp
    ${CMAKE_SOURCE_DIR}/src/base/sharelogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/wizardlogic.cpp
)
target_include_directories(kvm-assistant-theme-probe PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-theme-probe PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Xml
    Qt6::DBus
    Qt6::Concurrent
    Qt6::Network
    Dtk6::Core
    Dtk6::Gui
    Dtk6::Widget
    PkgConfig::LIBVIRT
)

add_test(NAME ui-matrix COMMAND kvm-assistant-test-ui-matrix)
set_tests_properties(ui-matrix PROPERTIES
    TIMEOUT 30
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;XDG_DATA_HOME=${CMAKE_BINARY_DIR}/tmp-xdg-data;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/tmp-xdg-config;M4_SCREENSHOT_DIR=${CMAKE_SOURCE_DIR}/evidence/M4/ui;P1_SCREENSHOT_DIR=${CMAKE_SOURCE_DIR}/evidence/P1/ui;M1_SCREENSHOT_DIR=${CMAKE_SOURCE_DIR}/evidence/M1/ui;M2_SCREENSHOT_DIR=${CMAKE_SOURCE_DIR}/evidence/M2/ui"
)
add_test(NAME ui-matrix-hidpi COMMAND kvm-assistant-test-ui-matrix)
set_tests_properties(ui-matrix-hidpi PROPERTIES
    TIMEOUT 30
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=1.75;XDG_DATA_HOME=${CMAKE_BINARY_DIR}/tmp-xdg-data;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/tmp-xdg-config;M4_SCREENSHOT_DIR=${CMAKE_SOURCE_DIR}/evidence/M4/ui;P1_SCREENSHOT_DIR=${CMAKE_SOURCE_DIR}/evidence/P1/ui;M1_SCREENSHOT_DIR=${CMAKE_SOURCE_DIR}/evidence/M1/ui;M2_SCREENSHOT_DIR=${CMAKE_SOURCE_DIR}/evidence/M2/ui"
)

add_executable(kvm-assistant-test-vmdetailpage
    test_vmdetailpage.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/vmdetailpage.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/configgrid.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/configtransaction.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtservice.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtworker.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtreader.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirtwriter.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirttypes.cpp
    ${CMAKE_SOURCE_DIR}/src/base/xmlbuilder.cpp
    ${CMAKE_SOURCE_DIR}/src/base/capabilitytable.cpp
    ${CMAKE_SOURCE_DIR}/src/base/snapshotlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/domaincopy.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmconfiglogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/isolibrary.cpp
    ${CMAKE_SOURCE_DIR}/src/base/errorl10n.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmstate.cpp
    ${CMAKE_SOURCE_DIR}/src/base/viewerlauncher.cpp
    ${CMAKE_SOURCE_DIR}/src/base/uitokens.cpp
    ${CMAKE_SOURCE_DIR}/src/base/wizardlogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/sharelogic.cpp
    ${CMAKE_SOURCE_DIR}/src/base/appconfig.cpp
)
target_include_directories(kvm-assistant-test-vmdetailpage PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-vmdetailpage PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Xml
    Qt6::Network
    Dtk6::Core
    PkgConfig::LIBVIRT
)
add_test(NAME vmdetailpage COMMAND kvm-assistant-test-vmdetailpage)
set_tests_properties(vmdetailpage PROPERTIES
    TIMEOUT 20
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)
