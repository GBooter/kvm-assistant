// 2.0.0 真机端对：真实 SPICE 服务器连接验证（需本机存在 spice-client-glib 且手工提供端点）。
// 不依赖唯一环境：未设置 KVM_SPICE_TEST_ENDPOINT 时自动 QSKIP，普通 ctest 仍全绿；
// 真机验证命令：KVM_SPICE_TEST_ENDPOINT=127.0.0.1:5931 ./kvm-assistant-test-spice-real
// 可选认证用例：KVM_SPICE_TEST_AUTH_ENDPOINT=127.0.0.1:5932（QEMU 密码认证，密码 secret）+
//               KVM_SPICE_TEST_WRONG_PASSWORD=wrong + KVM_SPICE_TEST_PASSWORD=secret。
#include "view/spicedisplaysession.h"

#include <QFileInfo>
#include <QImage>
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
};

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

QTEST_GUILESS_MAIN(TestSpiceReal)
#include "test_spice_real.moc"
