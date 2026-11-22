// 最小断言桩：证明 CTest 链路可用，M0 起替换为真实单元测试。
#include <QtCore/QCoreApplication>
#include <QtCore/QString>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    Q_UNUSED(app)
    const QString actual = QStringLiteral("ok");
    Q_ASSERT(actual == QStringLiteral("ok"));
    return 0;
}
