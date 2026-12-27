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
#include "view/networkcontroller.h"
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
#include <QSettings>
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
    {"10_about", nullptr, "aboutDialogHost"},
    {"11_network_editor", nullptr, "networkEditorDialogHost"},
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
    NetworkController networkController(&libvirt, &shell);
    SnapshotController snapshotController(&libvirt, &shell);
    StorageController storageController(&libvirt, &config);
    IsoController isoController(&libvirt, &config);
    // CD/DVD 页截图用：在扫描目录放一个稀疏 3 GiB ISO，让「当前光驱」卡展示真实大小。
    const QString probeIsoPath = isoDir.filePath(QStringLiteral("deepin-desktop-23.1-amd64.iso"));
    {
        QFile probeIso(probeIsoPath);
        QVERIFY(probeIso.open(QIODevice::WriteOnly));
        QVERIFY(probeIso.resize(3LL * 1024 * 1024 * 1024));
        probeIso.close();
    }
    // 第二张未挂载镜像：验证 ISO 镜像库可选行与「准备挂载」确认条截图。
    const QString probeIso2Path = isoDir.filePath(QStringLiteral("ubuntu-26.04-desktop-amd64.iso"));
    {
        QFile probeIso2(probeIso2Path);
        QVERIFY(probeIso2.open(QIODevice::WriteOnly));
        QVERIFY(probeIso2.resize(2600LL * 1024 * 1024));
        probeIso2.close();
    }
    // 首选项 ISO 库与下载页与镜像库共用生效扫描目录：优先写入配置（真实一致），后端不可用再退回 override。
    if (config.available()) {
        config.setIsoScanDirs({isoDir.path()});
        QSettings probeSettings;
        probeSettings.setValue(QStringLiteral("iso/scanDirsInitialized"), true);
        probeSettings.sync();
    } else {
        isoController.setScanDirsOverride({isoDir.path()});
    }
    isoController.refresh();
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
        libvirtdata::DiskInfo probeCdrom;
        probeCdrom.target = QStringLiteral("sda");
        probeCdrom.bus = QStringLiteral("sata");
        probeCdrom.device = QStringLiteral("cdrom");
        probeCdrom.format = QStringLiteral("raw");
        probeCdrom.path = probeIsoPath;
        detail.disks << probeCdrom;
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
    {
        // 网络编辑器截图数据：NAT / 仅主机 / 一个用户创建的私有网络。
        libvirtdata::NetworkInfo nat;
        nat.name = QStringLiteral("default");
        nat.kind = QStringLiteral("nat");
        nat.cidr = QStringLiteral("10.0.122.0/24");
        nat.active = true;
        nat.autostart = true;
        libvirtdata::NetworkInfo hostOnly;
        hostOnly.name = QStringLiteral("hostonly0");
        hostOnly.kind = QStringLiteral("hostonly");
        hostOnly.cidr = QStringLiteral("192.168.10.0/24");
        hostOnly.active = true;
        hostOnly.autostart = true;
        libvirtdata::NetworkInfo privateNet;
        privateNet.name = QStringLiteral("lab-net");
        privateNet.kind = QStringLiteral("private");
        privateNet.cidr = QStringLiteral("192.168.20.0/24");
        privateNet.active = true;
        privateNet.autostart = true;
        networkController.applyNetworks({nat, hostOnly, privateNet});
    }
    shell.selectDomain(vm.name);
    shell.setActiveVmPowerState(QStringLiteral("running"));
    consoleController.openConsole(vm.name,
                                  QStringLiteral("<graphics type='spice' port='5900' listen='127.0.0.1'/>"));

    // 阶段 3：一次性离屏截图工具；Qt 6.8 + Chameleon 样式下，引擎析构阶段
    // DTK ScrollBar.qml 的延迟求值队列会访问已释放对象而段错误（所有断言已在此前完成）。
    // 将引擎留待进程退出由 OS 回收，避免触发该析构竞态。
    auto *engine = new QQmlApplicationEngine;
    engine->rootContext()->setContextProperty(QStringLiteral("Shell"), &shell);
    I18nController i18n(engine, QStringLiteral(KVM_QM_DIR "/kvm-assistant_en.qm"), nullptr);
    engine->rootContext()->setContextProperty(QStringLiteral("I18n"), &i18n);
    engine->rootContext()->setContextProperty(QStringLiteral("Settings"), &settings);
    engine->rootContext()->setContextProperty(QStringLiteral("Vm"), &vmController);
    engine->rootContext()->setContextProperty(QStringLiteral("ConfigCtl"), &configController);
    engine->rootContext()->setContextProperty(QStringLiteral("NetworkCtl"), &networkController);
    engine->rootContext()->setContextProperty(QStringLiteral("SnapshotCtl"), &snapshotController);
    engine->rootContext()->setContextProperty(QStringLiteral("StorageCtl"), &storageController);
    engine->rootContext()->setContextProperty(QStringLiteral("IsoCtl"), &isoController);
    engine->rootContext()->setContextProperty(QStringLiteral("EnvCtl"), &envController);
    engine->rootContext()->setContextProperty(QStringLiteral("WizardCtl"), &wizardController);
    engine->rootContext()->setContextProperty(QStringLiteral("ConsoleCtl"), &consoleController);

    engine->load(QUrl(QStringLiteral("qrc:/qml/AppShell.qml")));
    QVERIFY2(!engine->rootObjects().isEmpty(), "AppShell.qml failed to load");
    auto *root = qobject_cast<QQuickWindow *>(engine->rootObjects().first());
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
            else if (qstrcmp(scene.dialogHost, "aboutDialogHost") == 0)
                signal = "aboutRequested";
            if (qstrcmp(scene.dialogHost, "networkEditorDialogHost") == 0) {
                QVERIFY(QMetaObject::invokeMethod(&shell, "requestNetworkEditor"));
            } else {
                QVERIFY(QMetaObject::invokeMethod(&shell, signal));
            }
            QTest::qWait(120);
            if (qstrcmp(scene.dialogHost, "configDialogHost") == 0) {
                libvirt.domainDetailReady(QStringLiteral("probe-vm"), detail);
                QTRY_VERIFY(configController.loaded());
            }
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
            else if (qstrcmp(scene.dialogHost, "aboutDialogHost") == 0)
                want = QSize(520, 440);
            else if (qstrcmp(scene.dialogHost, "networkEditorDialogHost") == 0)
                want = QSize(780, 680);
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
                    // 显示页截图验证：显卡下拉 + 选中说明 + 折叠对比帮助。
                    QObject *displayNav = findByObjectName(root, QStringLiteral("configNav_display"));
                    QVERIFY(displayNav != nullptr);
                    QVERIFY(QMetaObject::invokeMethod(displayNav, "clicked"));
                    QTest::qWait(120);
                    QObject *cmp = findByObjectName(root, QStringLiteral("displayVideoCompare"));
                    QVERIFY(cmp != nullptr);
                    QCOMPARE(cmp->property("options").toList().size(), 4);
                    // 网络适配器页（以网卡为中心）另存一张截图，供布局回归目检；随后切回显示页。
                    QObject *networkNav = findByObjectName(root, QStringLiteral("configNav_network"));
                    QVERIFY(networkNav != nullptr);
                    QVERIFY(QMetaObject::invokeMethod(networkNav, "clicked"));
                    QTest::qWait(180);
                    {
                        const QImage netImage = target->grabWindow();
                        QVERIFY(!netImage.isNull());
                        const QString netPath = QDir(m_dir).filePath(
                            QStringLiteral("06_config_network_%1_%2.png").arg(
                                dark ? QStringLiteral("dark") : QStringLiteral("light"),
                                en ? QStringLiteral("en") : QStringLiteral("zh")));
                        QVERIFY2(netImage.save(netPath), qPrintable(netPath));
                    }
                    // CD/DVD 重设计页：当前光驱卡 + 双来源 + 待挂载占位；另存 ISO 镜像库弹层截图。
                    QObject *cdromNav = findByObjectName(root, QStringLiteral("configNav_cdrom"));
                    QVERIFY(cdromNav != nullptr);
                    QVERIFY(QMetaObject::invokeMethod(cdromNav, "clicked"));
                    QTest::qWait(220);
                    {
                        QObject *cdromCard = findByObjectName(root, QStringLiteral("cdromCard"));
                        QVERIFY(cdromCard != nullptr);
                        QObject *mountedName = findByObjectName(root, QStringLiteral("cdromMountedName"));
                        QVERIFY(mountedName != nullptr);
                        QVERIFY2(mountedName->property("text").toString().endsWith(
                                     QStringLiteral("deepin-desktop-23.1-amd64.iso")),
                                 qPrintable(mountedName->property("text").toString()));
                        const QImage cdImage = target->grabWindow();
                        QVERIFY(!cdImage.isNull());
                        const QString cdPath = QDir(m_dir).filePath(
                            QStringLiteral("06_config_cdrom_%1_%2.png").arg(
                                dark ? QStringLiteral("dark") : QStringLiteral("light"),
                                en ? QStringLiteral("en") : QStringLiteral("zh")));
                        QVERIFY2(cdImage.save(cdPath), qPrintable(cdPath));

                        QObject *pickBtn = findByObjectName(root, QStringLiteral("pickFromLibraryButton"));
                        QVERIFY(pickBtn != nullptr);
                        QVERIFY(QMetaObject::invokeMethod(pickBtn, "clicked"));
                        QTest::qWait(200);
                        QObject *libDlg = findByObjectName(root, QStringLiteral("cdromLibraryDialog"));
                        QVERIFY(libDlg != nullptr && libDlg->property("visible").toBool());
                        const QImage libImage = target->grabWindow();
                        QVERIFY(!libImage.isNull());
                        const QString libPath = QDir(m_dir).filePath(
                            QStringLiteral("06_config_cdrom_library_%1_%2.png").arg(
                                dark ? QStringLiteral("dark") : QStringLiteral("light"),
                                en ? QStringLiteral("en") : QStringLiteral("zh")));
                        QVERIFY2(libImage.save(libPath), qPrintable(libPath));
                        // 确认选择未挂载的 ubuntu-26.04：回到「准备挂载」确认条再截图，随后取消。
                        QObject *libConfirm = findByObjectName(root, QStringLiteral("cdromLibraryConfirm"));
                        QVERIFY(libConfirm != nullptr && libConfirm->property("enabled").toBool());
                        QVERIFY(QMetaObject::invokeMethod(libConfirm, "clicked"));
                        QTest::qWait(180);
                        QVERIFY(!libDlg->property("visible").toBool());
                        QObject *pendingPanel = findByObjectName(root, QStringLiteral("pendingMountPanel"));
                        QVERIFY(pendingPanel != nullptr && pendingPanel->property("visible").toBool());
                        QObject *pendingName = findByObjectName(root, QStringLiteral("pendingIsoName"));
                        QVERIFY(pendingName != nullptr);
                        QCOMPARE(pendingName->property("text").toString(),
                                 QStringLiteral("ubuntu-26.04-desktop-amd64.iso"));
                        QObject *pendingSource = findByObjectName(root, QStringLiteral("pendingSourceText"));
                        QVERIFY(pendingSource != nullptr);
                        QVERIFY(pendingSource->property("text").toString().contains(
                                    en ? QStringLiteral("ISO Library") : QStringLiteral("ISO 镜像库")));
                        const QImage pendingImage = target->grabWindow();
                        QVERIFY(!pendingImage.isNull());
                        const QString pendingPath = QDir(m_dir).filePath(
                            QStringLiteral("06_config_cdrom_pending_%1_%2.png").arg(
                                dark ? QStringLiteral("dark") : QStringLiteral("light"),
                                en ? QStringLiteral("en") : QStringLiteral("zh")));
                        QVERIFY2(pendingImage.save(pendingPath), qPrintable(pendingPath));
                        QObject *pendingCancel = findByObjectName(root, QStringLiteral("cancelPendingButton"));
                        QVERIFY(pendingCancel != nullptr);
                        QVERIFY(QMetaObject::invokeMethod(pendingCancel, "clicked"));
                        QTest::qWait(140);
                        QVERIFY(!pendingPanel->property("visible").toBool());
                    }
                    QVERIFY(QMetaObject::invokeMethod(displayNav, "clicked"));
                    QTest::qWait(180);
                } else if (qstrcmp(scene.name, "08_wizard") == 0) {
                    QObject *step2 = findByObjectName(root, QStringLiteral("wizardStep_2"));
                    QVERIFY(step2 != nullptr);
                    QCOMPARE(step2->property("text").toString(),
                             en ? QStringLiteral("3. Guest OS") : QStringLiteral("3. 客户机系统"));
                } else if (qstrcmp(scene.name, "10_about") == 0) {
                    QObject *title = findByObjectName(root, QStringLiteral("aboutTitle"));
                    QVERIFY(title != nullptr);
                    QCOMPARE(title->property("text").toString(),
                             en ? QStringLiteral("KVM Assistant") : QStringLiteral("KVM 助手"));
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

                // 2.0.15 重设计补充截图：ISO 镜像库「扫描目录」弹层 / 首选项 ISO 库与下载页。
                if (qstrcmp(scene.name, "04_iso") == 0) {
                    QObject *dirsBtn = findByObjectName(root, QStringLiteral("isoScanDirsButton"));
                    QVERIFY(dirsBtn != nullptr);
                    QVERIFY(QMetaObject::invokeMethod(dirsBtn, "clicked"));
                    QTest::qWait(200);
                    QObject *pop = findByObjectName(root, QStringLiteral("isoScanDirPopover"));
                    QVERIFY(pop != nullptr && pop->property("visible").toBool());
                    QObject *popRow = findByObjectName(root, QStringLiteral("isoPopDirRow_0"));
                    QVERIFY(popRow != nullptr);
                    QCOMPARE(popRow->property("path").toString(), isoDir.path());
                    const QImage popImage = target->grabWindow();
                    QVERIFY(!popImage.isNull());
                    const QString popPath = QDir(m_dir).filePath(
                        QStringLiteral("04_iso_scanpopover_%1_%2.png").arg(
                            dark ? QStringLiteral("dark") : QStringLiteral("light"),
                            en ? QStringLiteral("en") : QStringLiteral("zh")));
                    QVERIFY2(popImage.save(popPath), qPrintable(popPath));
                    QObject *popClose = findByObjectName(root, QStringLiteral("isoPopClose"));
                    QVERIFY(popClose != nullptr);
                    QVERIFY(QMetaObject::invokeMethod(popClose, "clicked"));
                    QTest::qWait(150);
                    QVERIFY(!pop->property("visible").toBool());
                } else if (qstrcmp(scene.name, "09_preferences") == 0) {
                    QObject *isoCat = findByObjectName(root, QStringLiteral("prefCat_iso"));
                    QVERIFY(isoCat != nullptr);
                    QVERIFY(QMetaObject::invokeMethod(isoCat, "clicked"));
                    // 拉高对话框以在同一张截图内完整呈现三组卡片。
                    for (QWindow *w : QGuiApplication::topLevelWindows()) {
                        auto *qw = qobject_cast<QQuickWindow *>(w);
                        if (qw != nullptr && qw != root && qw->isVisible())
                            qw->resize(880, 840);
                    }
                    QTest::qWait(300);
                    QObject *scanGroup = findByObjectName(root, QStringLiteral("prefScanGroup"));
                    QVERIFY(scanGroup != nullptr);
                    QObject *summary = findByObjectName(root, QStringLiteral("prefScanSummary"));
                    QVERIFY(summary != nullptr);
                    if (en) {
                        const QString summaryText = summary->property("text").toString();
                        QVERIFY2(summaryText.contains(QStringLiteral("ISO"))
                                     && !summaryText.contains(QStringLiteral("个")),
                                 qPrintable(summaryText));
                    }
                    const QImage isoImage = target->grabWindow();
                    QVERIFY(!isoImage.isNull());
                    const QString isoPath = QDir(m_dir).filePath(
                        QStringLiteral("09_preferences_iso_%1_%2.png").arg(
                            dark ? QStringLiteral("dark") : QStringLiteral("light"),
                            en ? QStringLiteral("en") : QStringLiteral("zh")));
                    QVERIFY2(isoImage.save(isoPath), qPrintable(isoPath));
                    QObject *generalCat = findByObjectName(root, QStringLiteral("prefCat_general"));
                    QVERIFY(generalCat != nullptr);
                    QVERIFY(QMetaObject::invokeMethod(generalCat, "clicked"));
                    for (QWindow *w : QGuiApplication::topLevelWindows()) {
                        auto *qw = qobject_cast<QQuickWindow *>(w);
                        if (qw != nullptr && qw != root && qw->isVisible())
                            qw->resize(860, 480);
                    }
                    QTest::qWait(180);
                }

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
    const auto roots = engine->rootObjects();
    for (QObject *object : roots) {
        if (auto *item = qobject_cast<QQuickItem *>(object))
            item->setParentItem(nullptr);
    }
}

QTEST_MAIN(TestQmlThemeProbe)
#include "qml_theme_probe.moc"
