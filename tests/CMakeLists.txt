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
