// 2.0.0 真机端对：真实 SPICE 服务器连接验证（需本机存在 spice-client-glib 且手工提供端点）。
// 不依赖唯一环境：未设置 KVM_SPICE_TEST_ENDPOINT 时自动 QSKIP，普通 ctest 仍全绿；
// 真机验证命令：KVM_SPICE_TEST_ENDPOINT=127.0.0.1:5931 ./kvm-assistant-test-spice-real
// 可选认证用例：KVM_SPICE_TEST_AUTH_ENDPOINT=127.0.0.1:5932（QEMU 密码认证，密码 secret）+
//               KVM_SPICE_TEST_WRONG_PASSWORD=wrong + KVM_SPICE_TEST_PASSWORD=secret。
#include "view/spicedisplaysession.h"

#include <QFileInfo>
#include <QImage>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace {

bool splitEndpoint(const QString &endpoint, QString &host, QString &port)
{
    const int sep = endpoint.lastIndexOf(QLatin1Char(':'));
    if (sep <= 0 || sep == endpoint.size() - 1)
        return false;
    host = endpoint.left(sep);
    port = endpoint.mid(sep + 1);
    return true;
}

} // namespace

class TestSpiceReal : public QObject
{
    Q_OBJECT

private slots:
    void test_realConnectFrameInputScreenshot();
    void test_authFailureAndSuccess();
    void test_unreachableReportsError();
    void test_serverDisconnectKeepsProcessAlive();
    void test_destroySessionAfterDisconnectKeepsProcessAlive();
    void test_repeatedConnectDisconnectKeepsProcessAlive();
    void test_reconnectSameSessionKeepsProcessAlive();
};

namespace {

// 启动一个最小 QEMU SPICE 服务端，返回进程对象；调用方负责 kill/wait。
bool startSpiceQemu(QProcess &qemu, quint16 port)
{
    qemu.setProgram(QStringLiteral("qemu-system-x86_64"));
    qemu.setArguments({QStringLiteral("-machine"), QStringLiteral("q35"),
                       QStringLiteral("-m"), QStringLiteral("256"),
                       QStringLiteral("-display"), QStringLiteral("none"),
                       QStringLiteral("-spice"),
                       QStringLiteral("port=%1,disable-ticketing=on").arg(port),
                       QStringLiteral("-vga"), QStringLiteral("qxl"),
                       QStringLiteral("-nodefaults"),
                       QStringLiteral("-serial"), QStringLiteral("none")});
    qemu.start();
    if (!qemu.waitForStarted(5000))
        return false;
    QTest::qWait(600);
    return true;
}

} // namespace

void TestSpiceReal::test_realConnectFrameInputScreenshot()
{
    const QString endpoint = qEnvironmentVariable("KVM_SPICE_TEST_ENDPOINT");
    if (endpoint.isEmpty())
        QSKIP("KVM_SPICE_TEST_ENDPOINT 未设置：跳过真机 SPICE 连接（普通 ctest 保持离线可跑）");
    QString host;
    QString port;
    QVERIFY2(splitEndpoint(endpoint, host, port), qPrintable(endpoint));

    SpiceDisplaySession session;
    QSignalSpy connectedSpy(&session, &SpiceDisplaySession::connectedChanged);
    QSignalSpy frameSpy(&session, &SpiceDisplaySession::frameUpdated);
    QSignalSpy cursorSpy(&session, &SpiceDisplaySession::cursorChanged);
    QSignalSpy sizeSpy(&session, &SpiceDisplaySession::frameSizeChanged);

    const QString problem = session.connectTo(host, port,
                                              qEnvironmentVariable("KVM_SPICE_TEST_PASSWORD"));
    QVERIFY2(problem.isEmpty(), qPrintable(problem));
    QTRY_VERIFY_WITH_TIMEOUT(session.isConnected(), 15000);
    QVERIFY2(!session.frame().isNull(), "主画面未创建");
    QVERIFY(session.frameSize().width() > 0 && session.frameSize().height() > 0);
    QVERIFY(!session.stats().isEmpty());

    // 等主画面/失效回调落地（glib 事件桥驱动）。
    QTRY_VERIFY_WITH_TIMEOUT(frameSpy.count() > 0, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(sizeSpy.count() > 0, 2000);
    // 给 BIOS/画面若干帧时间，捕获至少一帧非纯黑画面（真帧缓冲验证）。
    QTRY_VERIFY_WITH_TIMEOUT(([&session]() {
        const QImage image = session.frame();
        if (image.isNull())
            return false;
        for (int y = 0; y < image.height(); y += 8) {
            for (int x = 0; x < image.width(); x += 8) {
                if (qGray(image.pixel(x, y)) > 16)
                    return true;
            }
        }
        return false;
    })(), 10000);

    // 输入转发：键盘/鼠标/Ctrl+Alt+Del（真实 inputs 通道，不崩溃且计数增长）。
    session.sendKey(Qt::Key_A, true);
    session.sendKey(Qt::Key_A, false);
    session.sendMouse(10, 10, 1, 0);
    session.sendMouse(10, 10, 1, 1);
    session.sendMouse(10, 10, 1, 2);
    session.sendCtrlAltDel();
    QTRY_VERIFY_WITH_TIMEOUT(session.stats().contains(QStringLiteral("输入事件")), 2000);

    // 分辨率下发：客户机需安装并启动 spice-vdagent。先等 agent 上线，再请求
    // 一个非常规尺寸，确认客户机真的把主画面切到该尺寸（而不是只缩放宿主画面）。
    QTRY_VERIFY_WITH_TIMEOUT(session.isAgentConnected(), 20000);
    qInfo() << "AGENT_CONNECTED" << session.isAgentConnected()
            << "FRAME_BEFORE" << session.frameSize() << "STATS_BEFORE" << session.stats();
    QVERIFY2(session.applyMonitorConfig(1280, 720), "显示器配置未发送成功");
    qInfo() << "STATS_AFTER_SEND" << session.stats();
    QTRY_VERIFY_WITH_TIMEOUT(session.frameSize() == QSize(1280, 720), 15000);
    qInfo() << "FRAME_AFTER" << session.frameSize() << "STATS_AFTER" << session.stats();
    QVERIFY(session.stats().contains(QStringLiteral("1280×720")));

    // 截图落盘：真实帧 QImage 保存为 PNG，可重新读回且尺寸一致。
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString shot = dir.filePath(QStringLiteral("spice-real.png"));
    QVERIFY2(session.requestScreenshot(shot).isEmpty(), "截图失败");
    QVERIFY(QFileInfo::exists(shot) && QFileInfo(shot).size() > 0);
    QImage saved(shot);
    QVERIFY(!saved.isNull());
    QCOMPARE(saved.size(), session.frameSize());

    session.disconnect();
    QTRY_VERIFY_WITH_TIMEOUT(!session.isConnected(), 3000);
    QVERIFY(session.frame().isNull());
    Q_UNUSED(connectedSpy);
    Q_UNUSED(cursorSpy);
}

void TestSpiceReal::test_authFailureAndSuccess()
{
    const QString endpoint = qEnvironmentVariable("KVM_SPICE_TEST_AUTH_ENDPOINT");
    if (endpoint.isEmpty())
        QSKIP("KVM_SPICE_TEST_AUTH_ENDPOINT 未设置：跳过 SPICE 认证用例");
    QString host;
    QString port;
    QVERIFY2(splitEndpoint(endpoint, host, port), qPrintable(endpoint));
    const QString wrong = qEnvironmentVariable("KVM_SPICE_TEST_WRONG_PASSWORD",
                                               QStringLiteral("wrong-password"));
    const QString good = qEnvironmentVariable("KVM_SPICE_TEST_PASSWORD", QStringLiteral("secret"));

    {
        SpiceDisplaySession session;
        const QString problem = session.connectTo(host, port, wrong);
        QVERIFY2(problem.isEmpty(), qPrintable(problem));
        QTRY_VERIFY_WITH_TIMEOUT(!session.isConnected() && !session.lastError().isEmpty()
                                     || session.lastError().contains(QStringLiteral("认证失败")),
                                 10000);
        QVERIFY2(session.lastError().contains(QStringLiteral("认证失败")),
                 qPrintable(session.lastError()));
        session.disconnect();
    }
    {
        SpiceDisplaySession session;
        const QString problem = session.connectTo(host, port, good);
        QVERIFY2(problem.isEmpty(), qPrintable(problem));
        QTRY_VERIFY_WITH_TIMEOUT(session.isConnected(), 15000);
        QVERIFY(!session.frame().isNull());
        session.disconnect();
    }
}

void TestSpiceReal::test_unreachableReportsError()
{
    if (!qEnvironmentVariableIsSet("KVM_SPICE_TEST_ENDPOINT"))
        QSKIP("未启用真机 SPICE 测试");
    SpiceDisplaySession session;
    QSignalSpy connectedSpy(&session, &SpiceDisplaySession::connectedChanged);
    const QString problem = session.connectTo(QStringLiteral("127.0.0.1"), QStringLiteral("1"));
    QVERIFY(problem.isEmpty());
    // 端口 1 无监听：应通过 channel-event 报连接错误，并保持未连接状态。
    QTRY_VERIFY_WITH_TIMEOUT(!session.lastError().isEmpty() || connectedSpy.count() > 0, 12000);
    QVERIFY(!session.isConnected());
    QVERIFY2(!session.lastError().isEmpty(), "连接失败未给出原因");
    session.disconnect();
}

void TestSpiceReal::test_serverDisconnectKeepsProcessAlive()
{
    QProcess qemu;
    qemu.setProgram(QStringLiteral("qemu-system-x86_64"));
    qemu.setArguments({QStringLiteral("-machine"), QStringLiteral("q35"),
                       QStringLiteral("-m"), QStringLiteral("256"),
                       QStringLiteral("-display"), QStringLiteral("none"),
                       QStringLiteral("-spice"), QStringLiteral("port=15933,disable-ticketing=on"),
                       QStringLiteral("-vga"), QStringLiteral("qxl"),
                       QStringLiteral("-nodefaults"),
                       QStringLiteral("-serial"), QStringLiteral("none")});
    qemu.start();
    if (!qemu.waitForStarted(5000))
        QSKIP("qemu-system-x86_64 不可用，跳过 SPICE 服务端断开测试");
    QTest::qWait(600);

    SpiceDisplaySession session;
    const QString problem = session.connectTo(QStringLiteral("127.0.0.1"),
                                              QStringLiteral("15933"));
    QVERIFY2(problem.isEmpty(), qPrintable(problem));
    QTRY_VERIFY_WITH_TIMEOUT(session.isConnected(), 15000);

    // 模拟虚拟机关机：SPICE 服务端先断开，客户端随后清理会话。
    qemu.kill();
    qemu.waitForFinished(3000);
    QTest::qWait(300);
    session.disconnect();
    QVERIFY(!session.isConnected());
}

void TestSpiceReal::test_destroySessionAfterDisconnectKeepsProcessAlive()
{
    // 回归：打开虚拟机后点击主页 / 关闭虚拟机时，ConsoleView 析构会调用
    // ConsoleController::closeConsole → session->disconnect() + deleteLater()。
    // spice_session_disconnect() 的通道销毁是 GLib idle 异步执行；若 GLib 信号回调
    // 仍携带已释放的 Private*，后续主循环派发 main-agent-update/channel-destroy 就会
    // 触发 SIGSEGV。这里直接复现“断开后立即销毁”，再驱动 GLib 主循环验证进程存活。
    QProcess qemu;
    const quint16 port = 15934;
    if (!startSpiceQemu(qemu, port))
        QSKIP("qemu-system-x86_64 不可用，跳过 SPICE 会话销毁回归测试");
    {
        auto *session = new SpiceDisplaySession();
        const QString problem = session->connectTo(QStringLiteral("127.0.0.1"),
                                                   QString::number(port));
        QVERIFY2(problem.isEmpty(), qPrintable(problem));
        QTRY_VERIFY_WITH_TIMEOUT(session->isConnected(), 15000);
        session->disconnect();
        delete session;
    }
    // 让 Qt/GLib 主循环继续派发，覆盖异步 idle 销毁与残留信号。
    for (int i = 0; i < 12; ++i)
        QTest::qWait(50);
    qemu.kill();
    qemu.waitForFinished(3000);
    QVERIFY(true);
}

void TestSpiceReal::test_repeatedConnectDisconnectKeepsProcessAlive()
{
    // 回归：反复切标签/重连控制台（openConsole 多次进入 connectTo）时不能在重连
    // 的 disconnect 路径上留下悬垂回调。
    QProcess qemu;
    const quint16 port = 15935;
    if (!startSpiceQemu(qemu, port))
        QSKIP("qemu-system-x86_64 不可用，跳过 SPICE 重连回归测试");
    for (int i = 0; i < 5; ++i) {
        auto *session = new SpiceDisplaySession();
        const QString problem = session->connectTo(QStringLiteral("127.0.0.1"),
                                                   QString::number(port));
        QVERIFY2(problem.isEmpty(), qPrintable(problem));
        QTRY_VERIFY_WITH_TIMEOUT(session->isConnected(), 15000);
        session->disconnect();
        delete session;
        QTest::qWait(80);
    }
    qemu.kill();
    qemu.waitForFinished(3000);
    QVERIFY(true);
}

void TestSpiceReal::test_reconnectSameSessionKeepsProcessAlive()
{
    // 回归：双击虚拟机名/重复进入控制台会在已有会话上再次 openConsole → connectTo，
    // 内部先 disconnect 旧 SpiceSession 再建新连接；旧会话的 GLib 回调不能悬垂。
    QProcess qemu;
    const quint16 port = 15936;
    if (!startSpiceQemu(qemu, port))
        QSKIP("qemu-system-x86_64 不可用，跳过 SPICE 同会话重连回归测试");
    SpiceDisplaySession session;
    for (int i = 0; i < 4; ++i) {
        const QString problem = session.connectTo(QStringLiteral("127.0.0.1"),
                                                  QString::number(port));
        QVERIFY2(problem.isEmpty(), qPrintable(problem));
        QTRY_VERIFY_WITH_TIMEOUT(session.isConnected(), 15000);
    }
    session.disconnect();
    for (int i = 0; i < 10; ++i)
        QTest::qWait(50);
    qemu.kill();
    qemu.waitForFinished(3000);
    QVERIFY(true);
}

QTEST_GUILESS_MAIN(TestSpiceReal)
#include "test_spice_real.moc"
