# 断言式单元测试骨架。
# M0 起在此添加 XmlBuilder / 状态机 / 校验 / 错误映射等纯逻辑测试。
# 每个测试对应验收矩阵中的单元层 T-xx 证据路径。

add_executable(kvm-assistant-unit-stub unit_stub.cpp)
target_link_libraries(kvm-assistant-unit-stub PRIVATE
    Qt${QT_VERSION_MAJOR}::Core
)
add_test(NAME unit_stub COMMAND kvm-assistant-unit-stub)
