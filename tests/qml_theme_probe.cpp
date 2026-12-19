// 2.0.0 P7：亮/暗 × 中/英 全量截图矩阵探针（离屏 software 后端）。
// 九类界面：主页 / 运行控制台 / 环境管家 / ISO 库 / 存储池 / 配置中心 / 快照 /
// 新建向导 / 首选项（语言）。输出 evidence/2.0.0/theme/<场景>_<亮暗>_<中英>.png，
// 并用平均亮度断言证明亮/暗组合确实发生重绘（不再只是固定亮色骨架）。
#include "base/appconfig.h"
#include "base/envdetector.h"
#include "base/libvirtservice.h"
#include "base/libvirttypes.h"
#include "view/appcontroller.h"
#include "view/configcontroller.h"
#include "view/consolecontroller.h"
#include "view/envcontroller.h"
#include "view/i18ncontroller.h"
#include "view/isocontroller.h"
#include "view/settingscontroller.h"
#include "view/shellstate.h"
#include "view/snapshotcontroller.h"
#include "view/spicedisplayitem.h"
#include "view/storagecontroller.h"
#include "view/vmcontroller.h"
#include "view/wizardcontroller.h"

#include <QDir>
#include <QGuiApplication>
#include <DGuiApplicationHelper>
#include <QImage>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTest>
#include <QtQml/qqml.h>

DGUI_USE_NAMESPACE

#ifndef KVM_PROBE_OUTPUT_DIR
#define KVM_PROBE_OUTPUT_DIR "."
#endif
#ifndef KVM_QM_DIR
#define KVM_QM_DIR "."
#endif

namespace {

struct Scene {
    const char *name;
    const char *tab;        // 非空：工具/VM 标签；为空：对话框
    const char *dialogHost; // 非空：对话框场景
};

const Scene kScenes[] = {
    {"01_home", "home", nullptr},
    {"02_console", "vm:probe-vm", nullptr},
    {"03_env", "env", nullptr},
    {"04_iso", "iso", nullptr},
    {"05_storage", "storage", nullptr},
    {"06_config", nullptr, "configDialogHost"},
    {"07_snapshots", nullptr, "snapshotManagerHost"},
    {"08_wizard", nullptr, "createWizardHost"},
    {"09_preferences", nullptr, "preferencesDialogHost"},
};

double averageBrightness(const QImage &image)
{
    const QImage small = image.convertToFormat(QImage::Format_RGB32).scaled(
        64, 64, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    quint64 sum = 0;
    for (int y = 0; y < small.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(small.constScanLine(y));
        for (int x = 0; x < small.width(); ++x) {
            const QRgb px = line[x];
            sum += (qRed(px) + qGreen(px) + qBlue(px)) / 3;
        }
    }
    return double(sum) / double(small.width() * small.height());
}

QObject *findByObjectName(QObject *node, const QString &name, QSet<const QObject *> &seen)
{
    if (node == nullptr || seen.contains(node))
        return nullptr;
    seen.insert(node);
    if (node->objectName() == name)
        return node;
    const auto kids = node->children();
    for (QObject *child : kids) {
        if (QObject *found = findByObjectName(child, name, seen))
            return found;
    }
    if (auto *item = qobject_cast<QQuickItem *>(node)) {
        const auto visualKids = item->childItems();
        for (QQuickItem *child : visualKids) {
            if (QObject *found = findByObjectName(child, name, seen))
                return found;
        }
    } else if (auto *win = qobject_cast<QQuickWindow *>(node)) {
        return findByObjectName(win->contentItem(), name, seen);
    }
    return nullptr;
}

QObject *findByObjectName(QObject *root, const QString &name)
{
    QSet<const QObject *> seen;
    return findByObjectName(root, name, seen);
}

} // namespace

class TestQmlThemeProbe : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void test_themeMatrixGrab();

private:
    QString m_dir;
};

void TestQmlThemeProbe::initTestCase()
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QUICK_BACKEND", "software");
    qmlRegisterType<SpiceDisplayItem>("KVM.Console", 1, 0, "SpicePaintItem");
    m_dir = QStringLiteral(KVM_PROBE_OUTPUT_DIR);
    QVERIFY(QDir().mkpath(m_dir));
}

void TestQmlThemeProbe::test_themeMatrixGrab()
{
    QTemporaryDir isoDir;
    QVERIFY(isoDir.isValid());

    LibvirtService libvirt;               // 不 start：探针只截骨架，不连接 libvirtd
    AppConfig config;
    ShellState shell;
    AppController appController(&shell, &config, &libvirt, &shell);
    SettingsController settings(&config, &shell);
    VmController vmController(&shell, &libvirt, &shell);
    ConfigController configController(&libvirt, &shell);
    SnapshotController snapshotController(&libvirt, &shell);
    StorageController storageController(&libvirt, &config);
    IsoController isoController(&libvirt, &config);
    isoController.setScanDirsOverride({isoDir.path()});
    EnvController envController(&libvirt, nullptr, nullptr, nullptr, &shell);
    WizardController wizardController(&libvirt, nullptr, &shell);
    ConsoleController consoleController(&libvirt, &config, &shell);

    // 全部九卡绿灯：主页警示条不遮挡截图，环境管家仍展示九卡。
    QVector<env::CardResult> allGreen;
    const env::Card cards[] = {env::Card::CpuVirt, env::Card::KvmModule, env::Card::DevKvm,
                               env::Card::Packages, env::Card::Libvirtd, env::Card::Groups,
                               env::Card::DefaultNet, env::Card::DefaultPool,
                               env::Card::Win11Ready};
    for (env::Card card : cards) {
        env::CardResult result;
        result.card = card;
        result.state = env::State::Green;
        allGreen << result;
    }
    envController.setLocalOverride(allGreen);
    envController.applyLibvirtCards({});
    envController.refresh();

    libvirtdata::PoolDetail pool;
    pool.name = QStringLiteral("default");
    pool.path = QStringLiteral("/var/lib/libvirt/images");
    pool.active = true;
    pool.autostart = true;
    pool.capacityGiB = 200;
    pool.availableGiB = 120;
    libvirt.poolsReady({pool});
    isoController.refresh();

    libvirtdata::DomainInfo vm;
    vm.name = QStringLiteral("probe-vm");
    vm.state = vmstate::PowerState::Running;
    vm.vcpu = 4;
    vm.memoryMiB = 4096;
    vm.ip = QStringLiteral("192.168.122.42");
    libvirtdata::Snapshot snap;
    snap.domains << vm;
    libvirt.snapshotReady(snap);
    libvirtdata::DomainDetail detail;
    detail.name = vm.name;
    detail.vcpu = vm.vcpu;
    detail.memoryMiB = vm.memoryMiB;
    detail.videoModel = QStringLiteral("qxl");
    detail.snapshotCount = 2;
    {
        libvirtdata::DiskInfo probeDisk;
        probeDisk.target = QStringLiteral("vda");
        probeDisk.bus = QStringLiteral("virtio");
        probeDisk.device = QStringLiteral("disk");
        probeDisk.format = QStringLiteral("qcow2");
        probeDisk.path = QStringLiteral("/var/lib/libvirt/images/probe-vm.qcow2");
        probeDisk.capacityGiB = 60;
        detail.disks << probeDisk;
        libvirtdata::NicInfo probeNic;
        probeNic.mac = QStringLiteral("52:54:00:aa:bb:cc");
        probeNic.model = QStringLiteral("virtio");
        probeNic.type = QStringLiteral("network");
        probeNic.source = QStringLiteral("default");
        detail.nics << probeNic;
    }
    detail.spice = true;
    detail.spiceListen = QStringLiteral("127.0.0.1");
    detail.spicePort = 5900;
    libvirt.domainDetailReady(vm.name, detail);
    shell.selectDomain(vm.name);
    shell.setActiveVmPowerState(QStringLiteral("running"));
    consoleController.openConsole(vm.name,
                                  QStringLiteral("<graphics type='spice' port='5900' listen='127.0.0.1'/>"));

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("Shell"), &shell);
    I18nController i18n(&engine, QStringLiteral(KVM_QM_DIR "/kvm-assistant_en.qm"), nullptr);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &i18n);
    engine.rootContext()->setContextProperty(QStringLiteral("Settings"), &settings);
    engine.rootContext()->setContextProperty(QStringLiteral("Vm"), &vmController);
    engine.rootContext()->setContextProperty(QStringLiteral("ConfigCtl"), &configController);
    engine.rootContext()->setContextProperty(QStringLiteral("SnapshotCtl"), &snapshotController);
    engine.rootContext()->setContextProperty(QStringLiteral("StorageCtl"), &storageController);
    engine.rootContext()->setContextProperty(QStringLiteral("IsoCtl"), &isoController);
    engine.rootContext()->setContextProperty(QStringLiteral("EnvCtl"), &envController);
    engine.rootContext()->setContextProperty(QStringLiteral("WizardCtl"), &wizardController);
    engine.rootContext()->setContextProperty(QStringLiteral("ConsoleCtl"), &consoleController);

    engine.load(QUrl(QStringLiteral("qrc:/qml/AppShell.qml")));
    QVERIFY2(!engine.rootObjects().isEmpty(), "AppShell.qml failed to load");
    auto *root = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(root != nullptr);
    root->resize(1180, 760);
    root->show();
    QVERIFY(QTest::qWaitForWindowExposed(root));
    // 启动遮罩由 C++/3s 定时器隐藏；探针直接收起，避免所有截图都拍到启动页。
    if (QObject *startup = root->findChild<QObject *>(QStringLiteral("startupOverlay")))
        QMetaObject::invokeMethod(startup, "hide");
    QTest::qWait(300);

    double lightBrightness = 0.0;
    double darkBrightness = 0.0;
    int saved = 0;

    for (const Scene &scene : kScenes) {
        QObject *dialog = nullptr;
        if (scene.tab != nullptr) {
            if (qstrcmp(scene.tab, "vm:probe-vm") == 0)
                shell.openVmTab(QStringLiteral("probe-vm"));
            else if (qstrcmp(scene.tab, "home") == 0)
                shell.activateTab(QStringLiteral("home"));
            else {
                const QString tool = QString::fromLatin1(scene.tab);
                shell.openToolTab(tool);
            }
        } else {
            const char *signal = "preferencesRequested";
            if (qstrcmp(scene.dialogHost, "configDialogHost") == 0)
                signal = "configRequested";
            else if (qstrcmp(scene.dialogHost, "snapshotManagerHost") == 0)
                signal = "snapshotRequested";
            else if (qstrcmp(scene.dialogHost, "createWizardHost") == 0)
                signal = "wizardRequested";
            QVERIFY(QMetaObject::invokeMethod(&shell, signal));
            QTest::qWait(120);
            dialog = root->findChild<QObject *>(QString::fromLatin1(scene.dialogHost));
            QVERIFY2(dialog != nullptr, scene.dialogHost);
            dialog->setProperty("visible", true);
            // 离屏平台默认屏幕 800x800：show() 时对话框宽度被钳到 800，
            // 显示后按各对话框声明尺寸再 resize 回来，保证截图完整呈现内容。
            QTest::qWait(60);
            QSize want;
            if (qstrcmp(scene.dialogHost, "configDialogHost") == 0)
                want = QSize(900, 700);
            else if (qstrcmp(scene.dialogHost, "snapshotManagerHost") == 0)
                want = QSize(880, 600);
            else if (qstrcmp(scene.dialogHost, "createWizardHost") == 0)
                want = QSize(900, 680);
            else if (qstrcmp(scene.dialogHost, "preferencesDialogHost") == 0)
                want = QSize(860, 480);
            if (want.isValid()) {
                for (QWindow *w : QGuiApplication::topLevelWindows()) {
                    auto *qw = qobject_cast<QQuickWindow *>(w);
                    if (qw != nullptr && qw != root && qw->isVisible()) {
                        qw->resize(want);
                        break;
                    }
                }
            }
        }
        QTest::qWait(220);

        for (const char *lang : {"zh_CN", "en_US"}) {
            QVERIFY(i18n.setLanguage(QString::fromLatin1(lang)));
            for (bool dark : {false, true}) {
                shell.setDarkTheme(dark);
                // DTK 原生标题栏随系统 palette，QML 内容随 Tokens：探针同步两者，
                // 避免「亮色内容 + 暗色标题栏」的拼合截图。
                DGuiApplicationHelper::instance()->setPaletteType(
                    dark ? DGuiApplicationHelper::DarkType : DGuiApplicationHelper::LightType);
                // 主题/语言重绘分两帧落地：先给绑定与 retranslate 稳定时间，再截图。
                QTest::qWait(400);
                QCoreApplication::processEvents();

                QQuickWindow *target = root;
                if (dialog != nullptr) {
                    for (QWindow *w : QGuiApplication::topLevelWindows()) {
                        auto *qw = qobject_cast<QQuickWindow *>(w);
                        if (qw != nullptr && qw != root && qw->isVisible()) {
                            target = qw;
                            break;
                        }
                    }
                }
                // qsTr 重求值回归断言：D.DialogWindow 内 JS 数组字面量标签也必须随语言切换刷新。
                const bool en = qstrcmp(lang, "en_US") == 0;
                if (qstrcmp(scene.name, "09_preferences") == 0) {
                    QObject *cat = findByObjectName(root, QStringLiteral("prefCat_general"));
                    QVERIFY(cat != nullptr);
                    QCOMPARE(cat->property("text").toString(),
                             en ? QStringLiteral("General") : QStringLiteral("常规"));
                    QObject *langBtn = findByObjectName(root, QStringLiteral("lang_system"));
                    QVERIFY(langBtn != nullptr);
                    QCOMPARE(langBtn->property("text").toString(),
                             en ? QStringLiteral("Follow System") : QStringLiteral("跟随系统"));
                } else if (qstrcmp(scene.name, "06_config") == 0) {
                    QObject *nav = findByObjectName(root, QStringLiteral("configNav_memory"));
                    QVERIFY(nav != nullptr);
                    QCOMPARE(nav->property("text").toString(),
                             en ? QStringLiteral("Memory") : QStringLiteral("内存"));
                } else if (qstrcmp(scene.name, "08_wizard") == 0) {
                    QObject *step2 = findByObjectName(root, QStringLiteral("wizardStep_2"));
                    QVERIFY(step2 != nullptr);
                    QCOMPARE(step2->property("text").toString(),
                             en ? QStringLiteral("3. Guest OS") : QStringLiteral("3. 客户机系统"));
                } else if (qstrcmp(scene.name, "03_env") == 0) {
                    QObject *summary = findByObjectName(root, QStringLiteral("envSummaryText"));
                    QVERIFY(summary != nullptr);
                    const QString summaryText = summary->property("text").toString();
                    QVERIFY2(en ? summaryText.contains(QStringLiteral("Checks:"))
                                : summaryText.contains(QStringLiteral("九项检测")),
                             qPrintable(summaryText));
                    QObject *host = findByObjectName(root, QStringLiteral("envHostText"));
                    QVERIFY(host != nullptr);
                    QCOMPARE(host->property("text").toString(),
                             en ? QStringLiteral("Host resources unknown")
                                : QStringLiteral("宿主资源未知"));
                }

                const QImage image = target->grabWindow();
                QVERIFY(!image.isNull() && image.width() > 0 && image.height() > 0);

                const QString path = QDir(m_dir).filePath(
                    QStringLiteral("%1_%2_%3.png")
                        .arg(QString::fromLatin1(scene.name),
                             dark ? QStringLiteral("dark") : QStringLiteral("light"),
                             qstrcmp(lang, "en_US") == 0 ? QStringLiteral("en") : QStringLiteral("zh")));
                QVERIFY2(image.save(path), qPrintable(path));
                ++saved;

                const double brightness = averageBrightness(image);
                if (qstrcmp(scene.name, "01_home") == 0 && qstrcmp(lang, "zh_CN") == 0) {
                    if (dark) darkBrightness = brightness;
                    else lightBrightness = brightness;
                }
            }
        }

        if (dialog != nullptr) {
            dialog->setProperty("visible", false);
            QTest::qWait(80);
        }
    }

    qInfo() << "[qml-theme-probe] saved" << saved << "screenshots in" << m_dir;
    QCOMPARE(saved, int(sizeof(kScenes) / sizeof(kScenes[0])) * 4);
    // 真重绘断言：亮色亮度须明显高于暗色（Tokens.dark 经 Shell.darkTheme 生效）。
    QVERIFY2(lightBrightness - darkBrightness > 25.0,
             qPrintable(QStringLiteral("light=%1 dark=%2").arg(lightBrightness).arg(darkBrightness)));

    // 显式拆掉 QML 项与 Window 的父子关系，避免 Window 析构时 QML 场景仍在的悬空访问。
    root->hide();
    const auto roots = engine.rootObjects();
    for (QObject *object : roots) {
        if (auto *item = qobject_cast<QQuickItem *>(object))
            item->setParentItem(nullptr);
    }
}

QTEST_MAIN(TestQmlThemeProbe)
#include "qml_theme_probe.moc"
