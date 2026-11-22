// P0 最小工程骨架：仅验证 DApplication / DMainWindow / DLabel 编译与链接链。
// 业务逻辑（三页、EnvDetector、LibvirtService 等）在 M0~M4 逐步加入。

#include <DApplication>
#include <DMainWindow>
#include <DLabel>

#include <QCommandLineParser>

DWIDGET_USE_NAMESPACE

int main(int argc, char *argv[])
{
    DApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("kvm-assistant"));
    app.setOrganizationName(QStringLiteral("kvmassistant"));

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.process(app);

    DMainWindow window;
    window.setWindowTitle(app.applicationName());
    window.resize(960, 640);
    window.setCentralWidget(new DLabel(QStringLiteral("KVM assistant - skeleton")));
    window.show();

    return app.exec();
}
