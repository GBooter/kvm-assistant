// P6：ConsoleController 逻辑测试（SECURE XML 端点、多会话、只断显示、截图/输入意图）。
#include "view/consolecontroller.h"

#include "base/libvirtservice.h"
#include "base/vmstate.h"
#include "view/shellstate.h"
#include "view/spicedisplaysession.h"

#include <QFile>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QVariantList>
#include <QVariantMap>

class TestConsoleController : public QObject
{
    Q_OBJECT

private slots:
    void test_endpointParsing();
    void test_openSecureXmlAndMultiSession();
    void test_detailFallbackAndStateClose();
    void test_inputScreenshotAndExternal();

private:
    static QString secureXml(int port)
    {
        return QStringLiteral("<domain><graphics type='spice' listen='0.0.0.0' port='%1' "
                              "passwd='secret'/></domain>").arg(port);
    }
};

void TestConsoleController::test_endpointParsing()
{
    LibvirtService libvirt;
    ShellState shell;
    ConsoleController ctl(&libvirt, nullptr, &shell);

    const QVariantMap endpoint = ctl.endpointFor(secureXml(5900));
    QVERIFY(endpoint.value(QStringLiteral("valid")).toBool());
    QCOMPARE(endpoint.value(QStringLiteral("host")).toString(), QStringLiteral("127.0.0.1"));
    QCOMPARE(endpoint.value(QStringLiteral("port")).toInt(), 5900);
    QVERIFY(endpoint.value(QStringLiteral("hasPassword")).toBool());

    const QVariantMap invalid = ctl.endpointFor(
        QStringLiteral("<domain><graphics type='vnc' port='5900'/></domain>"));
    QVERIFY(!invalid.value(QStringLiteral("valid")).toBool());
    QVERIFY(!invalid.value(QStringLiteral("hasPassword")).toBool());
}

void TestConsoleController::test_openSecureXmlAndMultiSession()
{
    LibvirtService libvirt;
    ShellState shell;
    ConsoleController ctl(&libvirt, nullptr, &shell);
    QSignalSpy dispatched(&ctl, &ConsoleController::actionDispatched);
    QSignalSpy powerSpy(&shell, &ShellState::powerActionInvoked);

    const QString problem = ctl.openConsole(QStringLiteral("vm-a"), secureXml(5900));
    // SPICE 开发包缺失时会话层给出明确错误；会话与下发仍然成立，便于离屏验证。
    if (!ctl.spiceAvailable())
        QVERIFY(problem.contains(QStringLiteral("未编译")));
    QCOMPARE(ctl.sessionCount(), 1);
    QCOMPARE(dispatched.count(), 1);
    QCOMPARE(dispatched.at(0).at(0).toString(), QStringLiteral("openConsole"));
    const QVariantList args = dispatched.at(0).at(1).toList();
    QCOMPARE(args.at(0).toString(), QStringLiteral("vm-a"));
    QCOMPARE(args.at(1).toString(), QStringLiteral("127.0.0.1"));
    QCOMPARE(args.at(2).toInt(), 5900);
    QCOMPARE(ctl.sessions().at(0).toMap().value(QStringLiteral("name")).toString(),
             QStringLiteral("vm-a"));
    QVERIFY(ctl.displayFor(QStringLiteral("vm-a")) != nullptr);

    ctl.openConsole(QStringLiteral("vm-b"), secureXml(5901));
    QCOMPARE(ctl.sessionCount(), 2);   // ≥2 标签并发：会话各自保留
    ctl.setActiveDomain(QStringLiteral("vm-b"));
    QCOMPARE(ctl.domain(), QStringLiteral("vm-b"));
    QVERIFY(ctl.displayFor(QStringLiteral("vm-b")) != nullptr);

    // 非当前标签降频：会话仍存在，仅 active 标志切换。
    auto *sessionA = qobject_cast<SpiceDisplaySession *>(ctl.displayFor(QStringLiteral("vm-a")));
    auto *sessionB = qobject_cast<SpiceDisplaySession *>(ctl.displayFor(QStringLiteral("vm-b")));
    QVERIFY(sessionA && sessionB);
    QVERIFY(!sessionA->isActive());
    QVERIFY(sessionB->isActive());

    ctl.closeConsole(QStringLiteral("vm-a"));
    QCOMPARE(ctl.sessionCount(), 1);
    QCOMPARE(ctl.sessions().at(0).toMap().value(QStringLiteral("name")).toString(),
             QStringLiteral("vm-b"));
    ctl.closeAll();
    QCOMPARE(ctl.sessionCount(), 0);
    QCOMPARE(powerSpy.count(), 0);   // 关闭显示绝不触碰电源
}

void TestConsoleController::test_detailFallbackAndStateClose()
{
    LibvirtService libvirt;
    ShellState shell;
    ConsoleController ctl(&libvirt, nullptr, &shell);
    QSignalSpy dispatched(&ctl, &ConsoleController::actionDispatched);
    QSignalSpy powerSpy(&shell, &ShellState::powerActionInvoked);

    // 无 XML：先请求详情（不直接 libvirt 调用主线程），详情到达后再连接。
    QVERIFY(ctl.openConsole(QStringLiteral("vm-c")).isEmpty());
    QCOMPARE(dispatched.count(), 0);

    libvirtdata::DomainDetail detail;
    detail.name = QStringLiteral("vm-c");
    detail.spice = true;
    detail.spiceListen = QStringLiteral("0.0.0.0");
    detail.spicePort = 5902;
    libvirt.domainDetailReady(QStringLiteral("vm-c"), detail);

    QCOMPARE(ctl.sessionCount(), 1);
    QCOMPARE(dispatched.count(), 1);
    const QVariantList args = dispatched.at(0).at(1).toList();
    QCOMPARE(args.at(0).toString(), QStringLiteral("vm-c"));
    QCOMPARE(args.at(1).toString(), QStringLiteral("127.0.0.1"));
    QCOMPARE(args.at(2).toInt(), 5902);

    // 关机状态只关闭显示会话，不下发电源动作。
    libvirt.domainStateChanged(QStringLiteral("vm-c"),
                               static_cast<int>(vmstate::PowerState::Shutoff));
    QCOMPARE(ctl.sessionCount(), 0);
    QCOMPARE(powerSpy.count(), 0);
}

void TestConsoleController::test_inputScreenshotAndExternal()
{
    LibvirtService libvirt;
    ShellState shell;
    ConsoleController ctl(&libvirt, nullptr, &shell);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    QSignalSpy dispatched(&ctl, &ConsoleController::actionDispatched);
    QSignalSpy rejected(&ctl, &ConsoleController::actionRejected);
    QSignalSpy powerSpy(&shell, &ShellState::powerActionInvoked);

    ctl.openConsole(QStringLiteral("vm-d"), secureXml(5903));
    ctl.setActiveDomain(QStringLiteral("vm-d"));
    auto *session = qobject_cast<SpiceDisplaySession *>(ctl.displayFor(QStringLiteral("vm-d")));
    QVERIFY(session != nullptr);
    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(Qt::darkGreen);
    session->applyFrameForTest(image, QRect(0, 0, 8, 8), QSize(8, 8));
    QCOMPARE(ctl.frameSize(), QSize(8, 8));

    const QString shot = dir.filePath(QStringLiteral("console.png"));
    QCOMPARE(ctl.requestScreenshot(shot), QString());
    QVERIFY(QFile::exists(shot));
    QVERIFY(ctl.screenshotPath().contains(QStringLiteral("console.png")));
    QVERIFY(ctl.screenshotStatus().contains(QStringLiteral("已保存")));
    QCOMPARE(dispatched.last().at(0).toString(), QStringLiteral("screenshot"));

    ctl.sendCtrlAltDel();
    QCOMPARE(dispatched.last().at(0).toString(), QStringLiteral("sendCtrlAltDel"));
    ctl.sendKeyCombo(QStringLiteral("ctrl+alt+f1"));
    QCOMPARE(dispatched.last().at(0).toString(), QStringLiteral("sendKey"));
    QCOMPARE(dispatched.last().at(1).toList().at(1).toString(), QStringLiteral("ctrl+alt+f1"));
    QCOMPARE(powerSpy.count(), 0);

    // 外部回退：缺 virt-viewer 时返回明确错误，不伪装成功。
    const QString external = ctl.openExternal(QStringLiteral("vm-d"));
    if (!external.isEmpty())
        QVERIFY(!rejected.isEmpty());

    ctl.closeConsole(QStringLiteral("vm-d"));
    QCOMPARE(powerSpy.count(), 0);
}
QTEST_GUILESS_MAIN(TestConsoleController)
#include "test_consolecontroller.moc"
