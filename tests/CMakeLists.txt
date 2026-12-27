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

# ---- 1.5.0 阶段2：控制台纯逻辑（不依赖 spice-glib，默认构建即可跑） ----
add_executable(kvm-assistant-test-console
    test_console.cpp
    ${CMAKE_SOURCE_DIR}/src/console/spicegraphics.cpp
    ${CMAKE_SOURCE_DIR}/src/console/spiceframe.cpp
    ${CMAKE_SOURCE_DIR}/src/console/consolesessions.cpp
)
target_include_directories(kvm-assistant-test-console PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-console PRIVATE Qt6::Core Qt6::Xml)
add_test(NAME console COMMAND kvm-assistant-test-console)

# 阶段 3：电源控制纯逻辑单测（无条件编译，不依赖 spice/libvirt/Widgets）。
add_executable(kvm-assistant-test-powercontrol
    test_powercontrol.cpp
    ${CMAKE_SOURCE_DIR}/src/console/powercontrol.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmstate.cpp
)
target_include_directories(kvm-assistant-test-powercontrol PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-powercontrol PRIVATE Qt6::Core)
add_test(NAME powercontrol COMMAND kvm-assistant-test-powercontrol)

# 阶段 4：ISO 候选纯逻辑单测（无条件编译，不依赖 spice/libvirt/Widgets）。
add_executable(kvm-assistant-test-isocontrol
    test_isocontrol.cpp
    ${CMAKE_SOURCE_DIR}/src/console/isocontrol.cpp
    ${CMAKE_SOURCE_DIR}/src/base/isolibrary.cpp
)
target_include_directories(kvm-assistant-test-isocontrol PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-isocontrol PRIVATE Qt6::Core)
add_test(NAME isocontrol COMMAND kvm-assistant-test-isocontrol)

add_executable(kvm-assistant-test-startup-sequence
    test_startup_sequence.cpp
)
target_include_directories(kvm-assistant-test-startup-sequence PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-startup-sequence PRIVATE Qt6::Core)
add_test(NAME startup-sequence COMMAND kvm-assistant-test-startup-sequence)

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
    ${CMAKE_SOURCE_DIR}/src/view/vmlistmodel.cpp
    ${CMAKE_SOURCE_DIR}/src/base/libvirttypes.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmstate.cpp
    ${CMAKE_SOURCE_DIR}/src/base/vmorganization.cpp
)
target_include_directories(kvm-assistant-test-vmlistmodel PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-vmlistmodel PRIVATE Qt6::Core Qt6::Test)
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
    ${CMAKE_SOURCE_DIR}/src/view/configtransaction.cpp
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

# 2.0.0 P2：QML 对象树断言矩阵（仅 qml 后端构建；覆盖【方案】§7.3 第 1~5 项）。
if(TARGET kvm-assistant-core)
    qt6_add_resources(QML_MATRIX_QRC ${CMAKE_SOURCE_DIR}/src/qml/qml.qrc)
    add_executable(kvm-assistant-qml-matrix
        test_qml_matrix.cpp
        ${CMAKE_SOURCE_DIR}/src/view/shellstate.cpp
        ${CMAKE_SOURCE_DIR}/src/view/powermodel.cpp
        ${CMAKE_SOURCE_DIR}/src/view/i18ncontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/settingscontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/vmlistmodel.cpp
        ${CMAKE_SOURCE_DIR}/src/view/vmcontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/configtransaction.cpp
        ${CMAKE_SOURCE_DIR}/src/view/configcontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/systemfiledialog.cpp
        ${CMAKE_SOURCE_DIR}/src/view/snapshotcontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/storagecontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/isocontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/envcontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/wizardcontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/consolecontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/spicedisplaysession.cpp
        ${CMAKE_SOURCE_DIR}/src/view/spicedisplayitem.cpp
        ${QML_MATRIX_QRC}
    )
    target_include_directories(kvm-assistant-qml-matrix PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(kvm-assistant-qml-matrix PRIVATE
        kvm-assistant-core
        Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Test Qt6::Network Qt6::DBus
        Dtk6::Core Dtk6::Gui Dtk6::Declarative
        PkgConfig::LIBVIRT PkgConfig::LIBOSINFO
    )
    if(SPICE_FOUND)
        target_sources(kvm-assistant-qml-matrix PRIVATE
            ${CMAKE_SOURCE_DIR}/src/console/glibeventbridge.cpp)
        target_link_libraries(kvm-assistant-qml-matrix PRIVATE PkgConfig::SPICE)
    endif()
    add_test(NAME qml-matrix COMMAND kvm-assistant-qml-matrix)
    set_tests_properties(qml-matrix PROPERTIES
        TIMEOUT 90
        # 阶段 3：对象树断言不依赖 Chameleon 视觉；DTK ScrollBar.qml 在 offscreen 退出阶段
        # 有延迟求值竞态（Chameleon 特有），故本测试固定 Basic 样式；视觉验证仍由
        # qml-theme-probe 使用 Chameleon 完成。
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Basic;QML_DISABLE_DISK_CACHE=1;LD_LIBRARY_PATH=/usr/lib/x86_64-linux-gnu:/lib/x86_64-linux-gnu;XDG_DATA_HOME=${CMAKE_BINARY_DIR}/tmp-xdg-data;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/tmp-xdg-config"
    )

    # 2.0.0 P3：配置/快照控制器逻辑测试（覆盖原 VmDetailPage 六分节语义）。
    add_executable(kvm-assistant-test-configcontroller
        test_configcontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/configtransaction.cpp
        ${CMAKE_SOURCE_DIR}/src/view/configcontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/systemfiledialog.cpp
        ${CMAKE_SOURCE_DIR}/src/view/snapshotcontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/vmlistmodel.cpp
    )
    target_include_directories(kvm-assistant-test-configcontroller PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(kvm-assistant-test-configcontroller PRIVATE
        kvm-assistant-core
        Qt6::Core Qt6::Test Qt6::Network Qt6::DBus
        PkgConfig::LIBVIRT PkgConfig::LIBOSINFO
    )
    add_test(NAME configcontroller COMMAND kvm-assistant-test-configcontroller)
    set_tests_properties(configcontroller PROPERTIES
        TIMEOUT 60
        ENVIRONMENT "XDG_DATA_HOME=${CMAKE_BINARY_DIR}/tmp-xdg-data;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/tmp-xdg-config"
    )

    # 2.0.0 P4：存储池/ISO 镜像库控制器逻辑测试（覆盖旧 StoragePage/IsoLibraryPage 语义）。
    add_executable(kvm-assistant-test-storagecontroller
        test_storagecontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/storagecontroller.cpp
    )
    target_include_directories(kvm-assistant-test-storagecontroller PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(kvm-assistant-test-storagecontroller PRIVATE
        kvm-assistant-core
        Qt6::Core Qt6::Test
        PkgConfig::LIBVIRT PkgConfig::LIBOSINFO
    )
    add_test(NAME storagecontroller COMMAND kvm-assistant-test-storagecontroller)
    set_tests_properties(storagecontroller PROPERTIES
        TIMEOUT 60
        ENVIRONMENT "XDG_DATA_HOME=${CMAKE_BINARY_DIR}/tmp-xdg-data-storage;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/tmp-xdg-config-storage"
    )

    add_executable(kvm-assistant-test-isocontroller
        test_isocontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/isocontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/vmlistmodel.cpp
    )
    target_include_directories(kvm-assistant-test-isocontroller PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(kvm-assistant-test-isocontroller PRIVATE
        kvm-assistant-core
        Qt6::Core Qt6::Test
        PkgConfig::LIBVIRT PkgConfig::LIBOSINFO
    )
    add_test(NAME isocontroller COMMAND kvm-assistant-test-isocontroller)
    set_tests_properties(isocontroller PROPERTIES
        TIMEOUT 60
        ENVIRONMENT "XDG_DATA_HOME=${CMAKE_BINARY_DIR}/tmp-xdg-data-iso;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/tmp-xdg-config-iso"
    )

    # 2.0.0 P5：环境管家/新建向导控制器逻辑测试（覆盖旧 EnvManagerPage/CreateWizard 语义）。
    add_executable(kvm-assistant-test-envcontroller
        test_envcontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/envcontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/shellstate.cpp
        ${CMAKE_SOURCE_DIR}/src/view/powermodel.cpp
    )
    target_include_directories(kvm-assistant-test-envcontroller PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(kvm-assistant-test-envcontroller PRIVATE
        kvm-assistant-core
        Qt6::Core Qt6::Test
        PkgConfig::LIBVIRT PkgConfig::LIBOSINFO
    )
    add_test(NAME envcontroller COMMAND kvm-assistant-test-envcontroller)
    set_tests_properties(envcontroller PROPERTIES
        TIMEOUT 60
        ENVIRONMENT "XDG_DATA_HOME=${CMAKE_BINARY_DIR}/tmp-xdg-data-env;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/tmp-xdg-config-env"
    )

    add_executable(kvm-assistant-test-wizardcontroller
        test_wizardcontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/wizardcontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/shellstate.cpp
        ${CMAKE_SOURCE_DIR}/src/view/powermodel.cpp
    )
    target_include_directories(kvm-assistant-test-wizardcontroller PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(kvm-assistant-test-wizardcontroller PRIVATE
        kvm-assistant-core
        Qt6::Core Qt6::Test
        PkgConfig::LIBVIRT PkgConfig::LIBOSINFO
    )
    add_test(NAME wizardcontroller COMMAND kvm-assistant-test-wizardcontroller)
    set_tests_properties(wizardcontroller PROPERTIES
        TIMEOUT 60
        ENVIRONMENT "XDG_DATA_HOME=${CMAKE_BINARY_DIR}/tmp-xdg-data-wizard;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/tmp-xdg-config-wizard"
    )

    # 2.0.0 P6：控制台会话控制器（SECURE XML 端点/多会话/只断显示/截图与输入意图）。
    add_executable(kvm-assistant-test-consolecontroller
        test_consolecontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/consolecontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/spicedisplaysession.cpp
        ${CMAKE_SOURCE_DIR}/src/view/shellstate.cpp
        ${CMAKE_SOURCE_DIR}/src/view/powermodel.cpp
    )
    target_include_directories(kvm-assistant-test-consolecontroller PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(kvm-assistant-test-consolecontroller PRIVATE
        kvm-assistant-core
        Qt6::Core Qt6::Test
        PkgConfig::LIBVIRT PkgConfig::LIBOSINFO
    )
    if(SPICE_FOUND)
        target_sources(kvm-assistant-test-consolecontroller PRIVATE
            ${CMAKE_SOURCE_DIR}/src/console/glibeventbridge.cpp)
        target_link_libraries(kvm-assistant-test-consolecontroller PRIVATE PkgConfig::SPICE)
    endif()
    add_test(NAME consolecontroller COMMAND kvm-assistant-test-consolecontroller)
    set_tests_properties(consolecontroller PROPERTIES
        TIMEOUT 60
        ENVIRONMENT "XDG_DATA_HOME=${CMAKE_BINARY_DIR}/tmp-xdg-data-console;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/tmp-xdg-config-console"
    )

    # P6：控制台亮色截图探针（离屏 QQuickWindow::grabWindow）。
    qt6_add_resources(PROBE_QRC ${CMAKE_SOURCE_DIR}/src/qml/qml.qrc)
    add_executable(kvm-assistant-qml-theme-probe
        qml_theme_probe.cpp
        ${CMAKE_SOURCE_DIR}/src/view/shellstate.cpp
        ${CMAKE_SOURCE_DIR}/src/view/powermodel.cpp
        ${CMAKE_SOURCE_DIR}/src/view/i18ncontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/settingscontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/vmlistmodel.cpp
        ${CMAKE_SOURCE_DIR}/src/view/vmcontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/configtransaction.cpp
        ${CMAKE_SOURCE_DIR}/src/view/configcontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/networkcontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/systemfiledialog.cpp
        ${CMAKE_SOURCE_DIR}/src/view/snapshotcontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/storagecontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/isocontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/envcontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/wizardcontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/consolecontroller.cpp
        ${CMAKE_SOURCE_DIR}/src/view/spicedisplaysession.cpp
        ${CMAKE_SOURCE_DIR}/src/view/spicedisplayitem.cpp
        ${CMAKE_SOURCE_DIR}/src/view/appcontroller.cpp
        ${PROBE_QRC}
    )
    target_include_directories(kvm-assistant-qml-theme-probe PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_compile_definitions(kvm-assistant-qml-theme-probe PRIVATE
        KVM_PROBE_OUTPUT_DIR="${CMAKE_SOURCE_DIR}/evidence/2.0.0/theme"
        KVM_QM_DIR="${CMAKE_BINARY_DIR}/src/translations")
    target_link_libraries(kvm-assistant-qml-theme-probe PRIVATE
        kvm-assistant-core
        Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Test Qt6::Network Qt6::DBus
        Dtk6::Core Dtk6::Gui Dtk6::Declarative
        PkgConfig::LIBVIRT PkgConfig::LIBOSINFO
    )
    if(SPICE_FOUND)
        target_sources(kvm-assistant-qml-theme-probe PRIVATE
            ${CMAKE_SOURCE_DIR}/src/console/glibeventbridge.cpp)
        target_link_libraries(kvm-assistant-qml-theme-probe PRIVATE PkgConfig::SPICE)
    endif()
    add_test(NAME qml-theme-probe COMMAND kvm-assistant-qml-theme-probe)
    set_tests_properties(qml-theme-probe PROPERTIES
        TIMEOUT 90
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Chameleon;QML_DISABLE_DISK_CACHE=1;LD_LIBRARY_PATH=/usr/lib/x86_64-linux-gnu:/lib/x86_64-linux-gnu;XDG_DATA_HOME=${CMAKE_BINARY_DIR}/tmp-xdg-data-probe;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/tmp-xdg-config-probe"
    )

    # 2.0.0 真机端对：真实 SPICE 连接/认证/输入/截图（仅有 SPICE 开发包时构建；
    # 未设置 KVM_SPICE_TEST_ENDPOINT / KVM_SPICE_TEST_AUTH_ENDPOINT 时自动 QSKIP）。
    if(SPICE_FOUND)
        add_executable(kvm-assistant-test-spice-real
            test_spice_real.cpp
            ${CMAKE_SOURCE_DIR}/src/view/spicedisplaysession.cpp
            ${CMAKE_SOURCE_DIR}/src/console/glibeventbridge.cpp
        )
        target_include_directories(kvm-assistant-test-spice-real PRIVATE ${CMAKE_SOURCE_DIR}/src)
        target_link_libraries(kvm-assistant-test-spice-real PRIVATE
            kvm-assistant-core Qt6::Core Qt6::Gui Qt6::Test PkgConfig::SPICE)
        add_test(NAME spice-real COMMAND kvm-assistant-test-spice-real)
        set_tests_properties(spice-real PROPERTIES TIMEOUT 60)
    endif()
endif()

# ISO 访问权限检测与 ACL 授权（QEMU 只读最小权限）。
add_executable(kvm-assistant-test-isoaccess
    test_isoaccess.cpp
    ${CMAKE_SOURCE_DIR}/src/base/isoaccess.cpp
)
target_include_directories(kvm-assistant-test-isoaccess PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kvm-assistant-test-isoaccess PRIVATE Qt6::Core)
add_test(NAME isoaccess COMMAND kvm-assistant-test-isoaccess)

# 阶段 3：Tokens 对比度门禁（亮/暗 × 表面/语义底/主按钮/选中态，WCAG 2.1 AA ≥ 4.5:1）。
find_program(KVM_PYTHON3 python3)
if(KVM_PYTHON3)
    add_test(NAME tokens-contrast
        COMMAND ${KVM_PYTHON3} ${CMAKE_SOURCE_DIR}/tests/check_contrast.py
                ${CMAKE_SOURCE_DIR}/src/qml/components/Tokens.qml)
endif()
find_program(KVM_PYTHON3_COLORS python3)
if(KVM_PYTHON3_COLORS)
    add_test(NAME qml-no-hardcoded-colors
        COMMAND ${KVM_PYTHON3_COLORS} ${CMAKE_SOURCE_DIR}/tests/check_no_hardcoded_colors.py
                ${CMAKE_SOURCE_DIR}/src/qml)
endif()
