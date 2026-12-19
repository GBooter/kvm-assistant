# 2.0.0 P1：kvm-assistant-core 静态库。
# 抽取 src/base 全部纯逻辑（零 QtWidgets 依赖）+ console 纯逻辑 6 模块，
# 供 QML 后端控制器复用。widgets 后端（1.4.1）保持原源列表不动、零变化。
#
# 依据：实施计划 P1；【方案】§2.1「base + 抽取 kvm-assistant-core 静态库」。
# 注意：base 业务逻辑与接口不变（红线）；本库只做物理打包，不改任何 .cpp/.h。

set(CORE_SOURCES
    # ---- base：纯逻辑（无 QtWidgets；appconfig 仅依赖 Dtk::Core/DConfig）----
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/appconfig.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/uitokens.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/envdetector.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/packagekitservice.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/prefetchlogic.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/versioninfo.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/helperclient.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/setupstate.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/setuporchestrator.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/repairplan.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/xmlbuilder.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/capabilitytable.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/viewerlauncher.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/viewersession.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/sharelogic.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/wizardlogic.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/vmstate.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/vmorganization.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/libvirttypes.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/libvirtreader.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/libvirtwriter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/osidentity.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/libvirtworker.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/libvirtservice.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/snapshotlogic.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/domaincopy.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/vmconfiglogic.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/isolibrary.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/errorl10n.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/poolpolicy.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/envmanagerlogic.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/mirrorlogic.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/mirrorprobe.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/downloadlogic.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/aria2client.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/aria2engine.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../base/isodownloader.cpp
    # ---- console 纯逻辑（1.5.0 已完成，零 spice-glib / QWidget 依赖）----
    ${CMAKE_CURRENT_SOURCE_DIR}/../console/spicegraphics.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../console/spiceframe.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../console/consolesessions.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../console/powercontrol.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../console/isocontrol.cpp
)

add_library(kvm-assistant-core STATIC ${CORE_SOURCES})

# PUBLIC include： consumers（QML 控制器）直接用 "base/xxx.h" / "console/xxx.h"。
target_include_directories(kvm-assistant-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)

target_link_libraries(kvm-assistant-core PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Xml
    Qt6::Concurrent
    Qt6::Network
    Qt6::DBus
    Dtk6::Core
    PkgConfig::LIBVIRT
    PkgConfig::LIBOSINFO
)
