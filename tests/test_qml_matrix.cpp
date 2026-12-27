// 2.0.0 P2/P3：QML 对象树断言矩阵（【方案】§7.3 第 1~7 项：外壳 + 虚拟机设置 + 快照管理器）。
// 离屏（QT_QUICK_BACKEND=software / QT_QPA_PLATFORM=offscreen）加载 AppShell，
// 按 objectName 查对象树并断言属性/模型角色/门控/确认流程/标签规则/环境警示条。
// 退出码：Qt Test 语义（0 全过）。

#include "base/appconfig.h"
#include "base/envdetector.h"
#include "base/libvirtservice.h"
#include "base/libvirttypes.h"
#include "base/repairplan.h"
#include "base/setuporchestrator.h"
#include "base/setupstate.h"
#include "base/vmorganization.h"
#include "base/vmstate.h"
#include "view/configcontroller.h"
#include "view/consolecontroller.h"
#include "view/envcontroller.h"
#include "view/i18ncontroller.h"
#include "view/isocontroller.h"
#include "view/powermodel.h"
#include "view/settingscontroller.h"
#include "view/snapshotcontroller.h"
#include "view/shellstate.h"
#include "view/storagecontroller.h"
#include "view/vmcontroller.h"
#include "view/vmlistmodel.h"
#include "view/spicedisplayitem.h"
#include "view/wizardcontroller.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QQmlApplicationEngine>
#include <QtQml/qqml.h>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSet>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <QVariantList>
#include <QVariantMap>

class TestQmlMatrix : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();

    void test_vmListModelRoles();
    void test_menuBarFiveMenusNoTabs();
    void test_toolbarPowerDropdown();
    void test_menuPowerWiring();
    void test_confirmForceOffSetting();
    void test_libraryVisibility();
    void test_libraryTreeRendering();
    void test_libraryFolderTreeActions();
    void test_libraryTreeDragDropToFolder();
    void test_qmlInternalDragProbe();
    void test_libraryResizableAndAdaptive();
    void test_tabsRules();
    void test_tabBarRendering();
    void test_envReadyToggle();
    void test_configDialog();
    void test_snapshotManager();
    void test_snapshotClone();
    void test_storageToolPage();
    void test_isoLibraryEmptyStates();
    void test_isoToolPage();
    void test_envManagerPage();
    void test_createWizard();
    void test_entryWiring();
    void test_languagePersistence();
    void test_preferencesSettings();
    void test_displayBackendSettings();
    void test_vmTabSummary();
    void test_toolbarSnapshotAndEnvChip();
    void test_toolsAndAdvancedOptions();
    void test_autoOpenViewerConsumer();
    void test_menuCompleteness();
    void test_tabContextMenuFullscreenClose();
    void test_contextMenuActions();
    void test_shortcuts();
    void test_statusBar();
    void test_consoleView();
    void test_vmShutdownKeepsAppOpen();
    void test_switchHomeAndCloseVmTabKeepsConsoleSafe();
    void test_configDialogRunningStateGating();

private:
    QObject *obj(const QString &objectName) const;
    QList<QObject *> childrenByPrefix(const QString &prefix) const;
    QStringList enabledPowerIds() const;
    bool powerActionEnabled(const QString &id) const;
    bool powerActionDanger(const QString &id) const;
    void feedSnapshot(const QVector<libvirtdata::DomainInfo> &domains);

    ShellState *m_shell = nullptr;
    AppConfig *m_config = nullptr;
    LibvirtService *m_libvirt = nullptr;
    VmController *m_vm = nullptr;
    ConfigController *m_configCtl = nullptr;
    SnapshotController *m_snapshotCtl = nullptr;
    StorageController *m_storageCtl = nullptr;
    IsoController *m_isoCtl = nullptr;
    SetupOrchestrator *m_envOrch = nullptr;
    EnvController *m_envCtl = nullptr;
    WizardController *m_wizardCtl = nullptr;
    ConsoleController *m_consoleCtl = nullptr;
    QTemporaryDir m_envStateDir;
    QTemporaryDir m_isoDir;
    QString m_isoWinPath;
    QString m_isoLinuxPath;
    SettingsController *m_settings = nullptr;
    I18nController *m_i18n = nullptr;
    QQmlApplicationEngine *m_engine = nullptr;
    QObject *m_root = nullptr;
};

static libvirtdata::DomainInfo makeDomain(const QString &name, vmstate::PowerState state,
                                          int vcpu = 2, int memoryMiB = 4096)
{
    libvirtdata::DomainInfo d;
    d.name = name;
    d.state = state;
    d.vcpu = vcpu;
    d.memoryMiB = memoryMiB;
    return d;
}

static void collectByPrefix(QObject *o, const QString &prefix, QList<QObject *> &out,
                            QSet<const QObject *> &seen)
{
    if (!o || seen.contains(o))
        return;
    seen.insert(o);
    if (o->objectName().startsWith(prefix))
        out.append(o);
    // QObject 树 + Qt Quick 视觉子树（Repeater/ListView 委托挂在 childItems 而非 QObject children）。
    for (QObject *c : o->children())
        collectByPrefix(c, prefix, out, seen);
    if (auto *item = qobject_cast<QQuickItem *>(o)) {
        for (QQuickItem *c : item->childItems())
            collectByPrefix(c, prefix, out, seen);
    } else if (auto *win = qobject_cast<QQuickWindow *>(o)) {
        collectByPrefix(win->contentItem(), prefix, out, seen);
    }
}

QObject *TestQmlMatrix::obj(const QString &objectName) const
{
    if (!m_root)
        return nullptr;
    QList<QObject *> found;
    QSet<const QObject *> seen;
    collectByPrefix(m_root, objectName, found, seen);
    for (QObject *o : found) {
        if (o->objectName() == objectName)
            return o;
    }
    return nullptr;
}

QList<QObject *> TestQmlMatrix::childrenByPrefix(const QString &prefix) const
{
    QList<QObject *> result;
    if (!m_root)
        return result;
    QSet<const QObject *> seen;
    collectByPrefix(m_root, prefix, result, seen);
    return result;
}

void TestQmlMatrix::feedSnapshot(const QVector<libvirtdata::DomainInfo> &domains)
{
    libvirtdata::Snapshot snap;
    snap.domains = domains;
    m_vm->applySnapshot(snap);
    QCoreApplication::processEvents();
}

QStringList TestQmlMatrix::enabledPowerIds() const
{
    QStringList ids;
    PowerModel *model = m_shell->powerActions();
    for (int i = 0; i < model->rowCount(); ++i) {
        const QModelIndex idx = model->index(i, 0);
        if (model->data(idx, PowerModel::EnabledRole).toBool())
            ids << model->data(idx, PowerModel::ItemIdRole).toString();
    }
    return ids;
}

bool TestQmlMatrix::powerActionEnabled(const QString &id) const
{
    PowerModel *model = m_shell->powerActions();
    for (int i = 0; i < model->rowCount(); ++i) {
        const QModelIndex idx = model->index(i, 0);
        if (model->data(idx, PowerModel::ItemIdRole).toString() == id)
            return model->data(idx, PowerModel::EnabledRole).toBool();
    }
    return false;
}

bool TestQmlMatrix::powerActionDanger(const QString &id) const
{
    PowerModel *model = m_shell->powerActions();
    for (int i = 0; i < model->rowCount(); ++i) {
        const QModelIndex idx = model->index(i, 0);
        if (model->data(idx, PowerModel::ItemIdRole).toString() == id)
            return model->data(idx, PowerModel::DangerRole).toBool();
    }
    return false;
}

void TestQmlMatrix::initTestCase()
{
    // 与 main_qml 保持一致的 QSettings 身份（否则默认 "Unknown Organization" 路径可能写入失败）。
    QCoreApplication::setOrganizationName(QStringLiteral("kvmassistant"));
    QCoreApplication::setApplicationName(QStringLiteral("kvm-assistant"));
    QCoreApplication::setApplicationVersion(QStringLiteral(APP_VERSION));
    m_shell = new ShellState(this);
    m_config = new AppConfig(this);
    m_libvirt = new LibvirtService(this); // 不 start()：纯离屏断言，不连接 libvirtd
    m_vm = new VmController(m_shell, m_libvirt, this);
    m_configCtl = new ConfigController(m_libvirt, this);
    m_snapshotCtl = new SnapshotController(m_libvirt, this);

    // P4：清掉持久化键，准备独立扫描目录（避免受宿主目录/历史运行影响）。
    {
        QSettings settings;
        settings.remove(QStringLiteral("storage/favoritePools"));
        settings.remove(QStringLiteral("iso/favorites"));
        settings.remove(QStringLiteral("iso/recent"));
        settings.remove(QStringLiteral("iso/extraDirs"));
        settings.remove(QStringLiteral("iso/scanDirsInitialized"));
    }
    QVERIFY(m_isoDir.isValid());
    // 模拟 ISO 库目录对 QEMU 用户可读（实际库目录权限由授权流程保证）。
    QFile::setPermissions(m_isoDir.path(),
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner
                              | QFileDevice::ExeOwner | QFileDevice::ReadGroup
                              | QFileDevice::ExeGroup | QFileDevice::ReadOther
                              | QFileDevice::ExeOther);
    m_isoWinPath = m_isoDir.filePath(QStringLiteral("Win11_Qml.iso"));
    m_isoLinuxPath = m_isoDir.filePath(QStringLiteral("ubuntu-qml.iso"));
    {
        QFile win(m_isoWinPath);
        QVERIFY(win.open(QIODevice::WriteOnly));
        win.write(QByteArray(2048, 'w'));
        win.close();
        QFile::setPermissions(m_isoWinPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                           | QFileDevice::ReadGroup | QFileDevice::ReadOther);
        QFile linux(m_isoLinuxPath);
        QVERIFY(linux.open(QIODevice::WriteOnly));
        linux.write(QByteArray("abc"));
        linux.close();
        QFile::setPermissions(m_isoLinuxPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                             | QFileDevice::ReadGroup | QFileDevice::ReadOther);
    }
    m_storageCtl = new StorageController(m_libvirt, nullptr, this);
    m_isoCtl = new IsoController(m_libvirt, nullptr, this);
    m_isoCtl->setScanDirsOverride({m_isoDir.path()});

    // P5：环境管家/向导控制器（编排器不接真实依赖，避免离屏测试触发系统操作）。
    QVERIFY(m_envStateDir.isValid());
    m_envOrch = new SetupOrchestrator(nullptr, nullptr, nullptr, m_envStateDir.path(), this);
    m_envCtl = new EnvController(m_libvirt, m_envOrch, nullptr, nullptr, m_shell, this);
    m_wizardCtl = new WizardController(m_libvirt, nullptr, m_shell, this);
    m_wizardCtl->setHostOverride(8, 16384);
    m_consoleCtl = new ConsoleController(m_libvirt, nullptr, m_shell, this);
    qmlRegisterType<SpiceDisplayItem>("KVM.Console", 1, 0, "SpicePaintItem");
    // 测试用默认注入：6 本地 + 3 libvirt 全绿（避免打开环境页时触发真实探测覆盖 Shell 状态）。
    {
        QVector<env::CardResult> local;
        const env::Card localOrder[] = {env::Card::CpuVirt, env::Card::KvmModule,
                                        env::Card::DevKvm, env::Card::Packages,
                                        env::Card::Groups, env::Card::Win11Ready};
        for (env::Card card : localOrder) {
            env::CardResult result;
            result.card = card;
            result.state = env::State::Green;
            local << result;
        }
        QVector<env::CardResult> virt;
        const env::Card virtOrder[] = {env::Card::Libvirtd, env::Card::DefaultNet,
                                       env::Card::DefaultPool};
        for (env::Card card : virtOrder) {
            env::CardResult result;
            result.card = card;
            result.state = env::State::Green;
            virt << result;
        }
        m_envCtl->setLocalOverride(local);
        m_envCtl->applyLibvirtCards(virt);
    }

    m_settings = new SettingsController(m_config, m_shell);
    m_engine = new QQmlApplicationEngine(this);
    m_i18n = new I18nController(m_engine, QStringLiteral("/nonexistent/kvm-assistant_en.qm"),
                                m_shell, m_config);

    m_engine->rootContext()->setContextProperty(QStringLiteral("Shell"), m_shell);
    m_engine->rootContext()->setContextProperty(QStringLiteral("I18n"), m_i18n);
    m_engine->rootContext()->setContextProperty(QStringLiteral("Settings"), m_settings);
    m_engine->rootContext()->setContextProperty(QStringLiteral("Vm"), m_vm);
    m_engine->rootContext()->setContextProperty(QStringLiteral("ConfigCtl"), m_configCtl);
    m_engine->rootContext()->setContextProperty(QStringLiteral("SnapshotCtl"), m_snapshotCtl);
    m_engine->rootContext()->setContextProperty(QStringLiteral("StorageCtl"), m_storageCtl);
    m_engine->rootContext()->setContextProperty(QStringLiteral("IsoCtl"), m_isoCtl);
    m_engine->rootContext()->setContextProperty(QStringLiteral("EnvCtl"), m_envCtl);
    m_engine->rootContext()->setContextProperty(QStringLiteral("WizardCtl"), m_wizardCtl);
    m_engine->rootContext()->setContextProperty(QStringLiteral("ConsoleCtl"), m_consoleCtl);

    m_engine->load(QUrl(QStringLiteral("qrc:/qml/AppShell.qml")));
    QVERIFY2(!m_engine->rootObjects().isEmpty(), "AppShell.qml should load");
    m_root = m_engine->rootObjects().first();

    QTRY_VERIFY2(obj(QStringLiteral("mainToolBar")) != nullptr, "mainToolBar should exist");

    // 预置两台 VM：win10（已关机）、ubuntu（运行中）。
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
    QCOMPARE(m_vm->vmCount(), 2);
}

void TestQmlMatrix::cleanupTestCase()
{
    // engine 持有 AppShell 窗口；测试结束随进程退出（不显式销毁避免 QML 析构顺序问题）。
}

void TestQmlMatrix::test_vmListModelRoles()
{
    auto *model = qobject_cast<VmListModel *>(m_vm->model());
    QVERIFY(model != nullptr);
    QCOMPARE(model->rowCount(), 2);

    // Q2 状态归一：stateKey 稳定字符串 + stateText 保持原展示语义。
    QCOMPARE(VmListModel::stateKey(vmstate::PowerState::Shutoff), QStringLiteral("shutoff"));
    QCOMPARE(VmListModel::stateKey(vmstate::PowerState::Running), QStringLiteral("running"));
    QCOMPARE(VmListModel::stateKey(vmstate::PowerState::Paused), QStringLiteral("paused"));
    QCOMPARE(VmListModel::stateKey(vmstate::PowerState::Crashed), QStringLiteral("crashed"));
    QCOMPARE(VmListModel::stateKey(vmstate::PowerState::Unknown), QStringLiteral("unknown"));

    int winRow = model->rowOf(QStringLiteral("win10"));
    int ubuRow = model->rowOf(QStringLiteral("ubuntu"));
    QVERIFY(winRow >= 0 && ubuRow >= 0);

    const QModelIndex winIdx = model->index(winRow, 0);
    QCOMPARE(model->data(winIdx, VmListModel::NameRole).toString(), QStringLiteral("win10"));
    QCOMPARE(model->data(winIdx, VmListModel::StateRole).toString(), QStringLiteral("shutoff"));
    QCOMPARE(model->data(winIdx, VmListModel::StateTextRole).toString(), QStringLiteral("已关机"));
    QCOMPARE(model->data(winIdx, VmListModel::VcpuRole).toInt(), 4);
    QCOMPARE(model->data(winIdx, VmListModel::MemoryRole).toInt(), 8192);

    // 主页 6 列所需新角色：未填充时回落 "—"；填充后正确暴露。
    QCOMPARE(model->data(winIdx, VmListModel::OsNameRole).toString(), QStringLiteral("—"));
    QCOMPARE(model->data(winIdx, VmListModel::NetworkRole).toString(), QStringLiteral("—"));
    QCOMPARE(model->data(winIdx, VmListModel::LocationRole).toString(), QStringLiteral("—"));
    QCOMPARE(model->data(winIdx, VmListModel::LastModifiedRole).toString(), QStringLiteral("—"));

    VmListModel::Meta meta;
    meta.osName = QStringLiteral("Windows 10");
    meta.network = QStringLiteral("NAT");
    meta.location = QStringLiteral("默认存储池");
    meta.lastModified = QStringLiteral("2026-12-17 21:00");
    model->setDomainMeta(QStringLiteral("win10"), meta);
    QCOMPARE(model->data(winIdx, VmListModel::OsNameRole).toString(), QStringLiteral("Windows 10"));
    QCOMPARE(model->data(winIdx, VmListModel::NetworkRole).toString(), QStringLiteral("NAT"));
    QCOMPARE(model->data(winIdx, VmListModel::LocationRole).toString(), QStringLiteral("默认存储池"));
    QCOMPARE(model->data(winIdx, VmListModel::LastModifiedRole).toString(), QStringLiteral("2026-12-17 21:00"));

    // 保存状态标记（Q2：saved 由 shutoff + hasSavedState 归一出）。
    QVERIFY(!model->hasSavedState(QStringLiteral("win10")));
    model->setHasSavedState(QStringLiteral("win10"), true);
    QVERIFY(model->data(winIdx, VmListModel::HasSavedStateRole).toBool());
    model->setHasSavedState(QStringLiteral("win10"), false);

    // 组织与文件夹过滤（复用 base vmorganization 语义）。
    vmorg::Data org;
    vmorg::Folder f;
    f.name = QStringLiteral("办公");
    org.folders.append(f);
    org.assignments.insert(QStringLiteral("win10"), QStringLiteral("办公"));
    model->setOrganization(org);
    model->setCurrentFolder(QStringLiteral("办公"));
    QCOMPARE(model->rowCount(), 1);
    QCOMPARE(model->domainAt(0)->name, QStringLiteral("win10"));
    model->setCurrentFolder(QStringLiteral("__uncategorized__"));
    QCOMPARE(model->rowCount(), 1);
    QCOMPARE(model->domainAt(0)->name, QStringLiteral("ubuntu"));

    // 复位：全部可见。
    model->setCurrentFolder(QStringLiteral("__all__"));
    model->setOrganization(vmorg::Data());
    QCOMPARE(model->rowCount(), 2);
}

void TestQmlMatrix::test_menuBarFiveMenusNoTabs()
{
    QObject *menuBar = obj(QStringLiteral("menuBar"));
    QVERIFY2(menuBar != nullptr, "menuBar should exist");

    // §7.3-1：恰 5 个顶级菜单（文件/编辑/查看/虚拟机/帮助），不存在「标签页」菜单。
    const QVariant menusVar = menuBar->property("menus");
    const QVariantList menus = menusVar.toList();
    QCOMPARE(menus.size(), 5);

    QStringList keys;
    for (const QVariant &m : menus) {
        const QVariantMap map = m.toMap();
        keys << map.value(QStringLiteral("key")).toString();
        const QString label = map.value(QStringLiteral("label")).toString();
        QVERIFY2(!label.contains(QStringLiteral("标签页")), "must not contain 标签页 menu");
        QVERIFY2(!label.contains(QStringLiteral("Tab"), Qt::CaseInsensitive) || label == QStringLiteral("标签页"),
                 "must not contain a tabs menu");
    }
    QCOMPARE(keys, QStringList({QStringLiteral("file"), QStringLiteral("edit"),
                                QStringLiteral("view"), QStringLiteral("vm"),
                                QStringLiteral("help")}));

    // 顶级按钮对象树：menus 恰为 5 个、无 menu_tabs。
    const QList<QObject *> menuButtons = childrenByPrefix(QStringLiteral("menu_"));
    QStringList buttonKeys;
    for (QObject *btn : menuButtons) {
        const QString name = btn->objectName();
        if (name == QStringLiteral("menuPopup") || name.startsWith(QStringLiteral("menuItem_")))
            continue;
        buttonKeys << name.mid(5); // strip "menu_"
    }
    buttonKeys.removeDuplicates();
    QCOMPARE(buttonKeys.size(), 5);
    QVERIFY(!buttonKeys.contains(QStringLiteral("tabs")));

    // 二级子菜单存在：查看›显示/隐藏库、虚拟机›关闭电源▸/快照▸。
    auto itemsOf = [&menus](const QString &key) -> QVariantList {
        for (const QVariant &m : menus) {
            const QVariantMap map = m.toMap();
            if (map.value(QStringLiteral("key")).toString() == key)
                return map.value(QStringLiteral("items")).toList();
        }
        return {};
    };
    bool foundToggleLibrary = false;
    for (const QVariant &it : itemsOf(QStringLiteral("view"))) {
        if (it.toMap().value(QStringLiteral("id")).toString() == QStringLiteral("toggleLibrary"))
            foundToggleLibrary = true;
    }
    QVERIFY2(foundToggleLibrary, "查看菜单必须包含 显示/隐藏库 (toggleLibrary)");

    bool foundShutdownMenu = false;
    bool foundSnapshotMenu = false;
    for (const QVariant &it : itemsOf(QStringLiteral("vm"))) {
        const QVariantMap map = it.toMap();
        const QString id = map.value(QStringLiteral("id")).toString();
        if (id == QStringLiteral("shutdownMenu") && map.value(QStringLiteral("sub")).toBool())
            foundShutdownMenu = true;
        if (id == QStringLiteral("snapshotMenu") && map.value(QStringLiteral("sub")).toBool())
            foundSnapshotMenu = true;
    }
    QVERIFY2(foundShutdownMenu, "虚拟机菜单必须包含 关闭电源▸ 子菜单");
    QVERIFY2(foundSnapshotMenu, "虚拟机菜单必须包含 快照▸ 子菜单");
}

void TestQmlMatrix::test_toolbarPowerDropdown()
{
    QObject *toolbar = obj(QStringLiteral("mainToolBar"));
    QObject *powerRoot = obj(QStringLiteral("mainPowerButton"));
    QObject *powerBtn = obj(QStringLiteral("powerMainButton"));
    QObject *libraryToggle = obj(QStringLiteral("toolLibrary"));
    QVERIFY2(toolbar != nullptr && powerRoot != nullptr && powerBtn != nullptr
             && libraryToggle != nullptr,
             "toolbar / library toggle / power dropdown controls should exist");

    // 工具栏最左侧提供「显示/隐藏库」按钮，紧邻其右为统一的「电源控制」按钮。
    auto *toolbarItem = qobject_cast<QQuickItem *>(toolbar);
    QVERIFY(toolbarItem != nullptr);
    QVERIFY(!toolbarItem->childItems().isEmpty());
    QQuickItem *layout = toolbarItem->childItems().first();
    QVERIFY(!layout->childItems().isEmpty());
    QCOMPARE(layout->childItems().first()->objectName(), QStringLiteral("toolLibrary"));
    QCOMPARE(layout->childItems().at(1)->objectName(), QStringLiteral("mainPowerButton"));
    QCOMPARE(libraryToggle->property("text").toString(), QStringLiteral("库"));
    QCOMPARE(libraryToggle->property("iconName").toString(), QStringLiteral("sidebar-hide"));
    QCOMPARE(libraryToggle->property("checked").toBool(), m_shell->libraryVisible());
    QVERIFY(QMetaObject::invokeMethod(libraryToggle, "clicked"));
    QTRY_VERIFY(!m_shell->libraryVisible());
    QTRY_VERIFY(!libraryToggle->property("checked").toBool());
    QTRY_COMPARE(libraryToggle->property("iconName").toString(), QStringLiteral("sidebar-show"));
    QVERIFY(QMetaObject::invokeMethod(libraryToggle, "clicked"));
    QTRY_VERIFY(m_shell->libraryVisible());
    QTRY_VERIFY(libraryToggle->property("checked").toBool());
    QTRY_COMPARE(libraryToggle->property("iconName").toString(), QStringLiteral("sidebar-hide"));

    // 电源控制为单一整按钮（无拆分的下拉箭头），文案固定为「电源控制」。
    QVERIFY(obj(QStringLiteral("powerMenuArrow")) == nullptr);

    // 动作模型来自权威 powercontrol（9 项），含强制关机/强制重启危险项。
    PowerModel *powerModel = m_shell->powerActions();
    QCOMPARE(powerModel->rowCount(), 9);
    QVERIFY(powerActionDanger(QStringLiteral("forceoff")));
    QVERIFY(powerActionDanger(QStringLiteral("forcereboot")));
    QVERIFY(powerActionDanger(QStringLiteral("abortstate")));

    // 无选中 VM：按钮禁用（不弹出无意义菜单）。
    m_shell->selectDomain(QString());
    QTRY_VERIFY(!powerBtn->property("enabled").toBool());
    QCOMPARE(powerBtn->property("text").toString(), QStringLiteral("电源控制"));
    QVERIFY2(!powerBtn->property("highlighted").toBool(),
             "disabled power button must not look like an active primary button");

    // 选中已关机 VM：按钮文案仍为「电源控制」，下拉仅「启动」可用。
    m_shell->selectDomain(QStringLiteral("win10"));
    QTRY_COMPARE(m_shell->activeVmPowerState(), QStringLiteral("shutoff"));
    QCOMPARE(m_shell->powerDefaultAction(), QStringLiteral("start"));
    QTRY_VERIFY(powerBtn->property("enabled").toBool());
    QTRY_COMPARE(powerBtn->property("text").toString(), QStringLiteral("电源控制"));
    QTRY_VERIFY(powerBtn->property("highlighted").toBool());
    QVERIFY(!powerBtn->property("danger").toBool());
    QCOMPARE(enabledPowerIds(), QStringList({QStringLiteral("start")}));

    // 选中运行中 VM：按钮文案保持统一；正常关机/强制关机/重启/强制重启/暂停/保存状态可用。
    m_shell->selectDomain(QStringLiteral("ubuntu"));
    QTRY_COMPARE(m_shell->activeVmPowerState(), QStringLiteral("running"));
    QCOMPARE(m_shell->powerDefaultAction(), QStringLiteral("shutdown"));
    QTRY_COMPARE(powerBtn->property("text").toString(), QStringLiteral("电源控制"));
    QCOMPARE(enabledPowerIds(),
             QStringList({QStringLiteral("shutdown"), QStringLiteral("reboot"),
                          QStringLiteral("pause"), QStringLiteral("forceoff"),
                          QStringLiteral("forcereboot"), QStringLiteral("savestate")}));
    QVERIFY(!powerActionEnabled(QStringLiteral("start")));
    QVERIFY(!powerActionEnabled(QStringLiteral("restorestate")));
    QVERIFY(!powerActionEnabled(QStringLiteral("abortstate")));

    // 已暂停：按钮文案保持统一，暂停项语义切换为继续。
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Paused, 2, 4096)});
    QTRY_COMPARE(m_shell->activeVmPowerState(), QStringLiteral("paused"));
    QCOMPARE(m_shell->powerDefaultAction(), QStringLiteral("resume"));
    QTRY_COMPARE(powerBtn->property("text").toString(), QStringLiteral("电源控制"));
    {
        bool pauseLabelIsResume = false;
        for (int i = 0; i < powerModel->rowCount(); ++i) {
            const QModelIndex idx = powerModel->index(i, 0);
            if (powerModel->data(idx, PowerModel::ItemIdRole).toString() == QStringLiteral("pause")) {
                pauseLabelIsResume = powerModel->data(idx, PowerModel::LabelRole).toString()
                                     == QStringLiteral("继续");
                QVERIFY(powerModel->data(idx, PowerModel::EnabledRole).toBool());
            }
        }
        QVERIFY2(pauseLabelIsResume, "paused state: pause action label should be 继续");
    }
    QVERIFY(powerActionEnabled(QStringLiteral("resume")) == false); // 9 项模型由 Pause 单向切换

    // 异常态（Crashed）：点击电源控制按钮展开下拉列表，不直接执行危险动作；选择强制关机仍走二次确认。
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Crashed, 2, 4096)});
    QTRY_COMPARE(m_shell->activeVmPowerState(), QStringLiteral("crashed"));
    QCOMPARE(m_shell->powerDefaultAction(), QStringLiteral("forceoff"));
    QTRY_VERIFY(powerBtn->property("enabled").toBool());
    QTRY_COMPARE(powerBtn->property("text").toString(), QStringLiteral("电源控制"));
    {
        QSignalSpy crashSpy(m_shell, &ShellState::powerActionInvoked);
        QObject *globalConfirm = obj(QStringLiteral("globalConfirmDialog"));
        QVERIFY(globalConfirm != nullptr);
        QVERIFY(QMetaObject::invokeMethod(powerBtn, "clicked"));
        QObject *powerMenu = obj(QStringLiteral("powerMenu"));
        QVERIFY(powerMenu != nullptr);
        QTRY_VERIFY(powerMenu->property("visible").toBool());
        QTRY_VERIFY(obj(QStringLiteral("powerAction_forceoff")) != nullptr);
        QCOMPARE(crashSpy.count(), 0);
        QVERIFY(QMetaObject::invokeMethod(powerMenu, "requestAction",
                                          Q_ARG(QVariant, QStringLiteral("forceoff")),
                                          Q_ARG(QVariant, true)));
        QTRY_VERIFY(globalConfirm->property("visible").toBool());
        QCOMPARE(globalConfirm->property("pendingActionId").toString(), QStringLiteral("forceoff"));
        QVERIFY(globalConfirm->property("message").toString().contains(QStringLiteral("未保存")));
        QCOMPARE(crashSpy.count(), 0);
        QObject *cancel = obj(QStringLiteral("confirmCancel"));
        QVERIFY(cancel != nullptr);
        QVERIFY(QMetaObject::invokeMethod(cancel, "clicked"));
        QTRY_VERIFY(!globalConfirm->property("visible").toBool());
        QCOMPARE(crashSpy.count(), 0);
    }

    // 恢复运行中快照并测试危险项二次确认（Cancel 不执行 / 确认才调用）。
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
    m_shell->selectDomain(QStringLiteral("ubuntu"));
    QTRY_COMPARE(m_shell->activeVmPowerState(), QStringLiteral("running"));

    QObject *powerMenu = obj(QStringLiteral("powerMenu"));
    QObject *confirmDialog = obj(QStringLiteral("globalConfirmDialog"));
    QObject *confirmCancel = obj(QStringLiteral("confirmCancel"));
    QObject *confirmOk = obj(QStringLiteral("confirmOk"));
    QVERIFY2(powerMenu != nullptr && confirmDialog != nullptr
             && confirmCancel != nullptr && confirmOk != nullptr,
             "power menu / global confirm dialog controls should exist");

    QSignalSpy powerSpy(m_shell, &ShellState::powerActionInvoked);

    // 触发危险项（等价于点击 PowerMenu 中的「强制关机」项）。
    const bool triggered1 = QMetaObject::invokeMethod(
        powerMenu, "requestAction",
        Q_ARG(QVariant, QStringLiteral("forceoff")), Q_ARG(QVariant, true));
    QVERIFY2(triggered1, "PowerMenu.requestAction should be invokable");
    QTRY_VERIFY2(confirmDialog->property("visible").toBool(), "ConfirmDialog should open for danger action");
    QCOMPARE(confirmDialog->property("pendingActionId").toString(), QStringLiteral("forceoff"));
    QVERIFY2(confirmDialog->property("message").toString().contains(QStringLiteral("未保存")),
             "confirm message must mention data loss");
    QVERIFY2(confirmDialog->property("message").toString().contains(QStringLiteral("ubuntu")),
             "confirm message must include VM name");

    // 取消：不调用电源动作，对话框关闭。
    QVERIFY(QMetaObject::invokeMethod(confirmCancel, "clicked"));
    QTRY_VERIFY(!confirmDialog->property("visible").toBool());
    QCOMPARE(powerSpy.count(), 0);

    // 再次触发并确认：调用 Shell.invokePowerAction("forceoff", "ubuntu")。
    QVERIFY(QMetaObject::invokeMethod(
        powerMenu, "requestAction",
        Q_ARG(QVariant, QStringLiteral("forceoff")), Q_ARG(QVariant, true)));
    QTRY_VERIFY(confirmDialog->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(confirmOk, "clicked"));
    QTRY_COMPARE(powerSpy.count(), 1);
    QCOMPARE(powerSpy.at(0).at(0).toString(), QStringLiteral("forceoff"));
    QCOMPARE(powerSpy.at(0).at(1).toString(), QStringLiteral("ubuntu"));
    QTRY_VERIFY(!confirmDialog->property("visible").toBool());

    // 右键（库）入口与工具栏共享同一动作模型与门控：打开右键菜单后，强制关机项可用且标危险。
    QObject *libraryPanel = obj(QStringLiteral("libraryPanel"));
    QVERIFY(libraryPanel != nullptr);
    const bool menuOpened = QMetaObject::invokeMethod(
        libraryPanel, "openContextMenu", Q_ARG(QVariant, QStringLiteral("ubuntu")));
    QVERIFY2(menuOpened, "LibraryPanel.openContextMenu should be invokable");
    QTRY_VERIFY2(obj(QStringLiteral("libPowerAction_forceoff")) != nullptr,
                 "library context menu power actions should be instantiated");
    QObject *libForceOff = obj(QStringLiteral("libPowerAction_forceoff"));
    QCOMPARE(libForceOff->property("actionEnabled").toBool(), powerActionEnabled(QStringLiteral("forceoff")));
    QCOMPARE(libForceOff->property("actionDanger").toBool(), powerActionDanger(QStringLiteral("forceoff")));
    QObject *libStart = obj(QStringLiteral("libPowerAction_start"));
    QVERIFY(libStart != nullptr);
    QCOMPARE(libStart->property("actionEnabled").toBool(), powerActionEnabled(QStringLiteral("start")));
    // 关闭右键菜单，避免遮挡后续窗口。
    QMetaObject::invokeMethod(libraryPanel, "closeContextMenu");
}

void TestQmlMatrix::test_menuPowerWiring()
{
    QObject *menuBar = obj(QStringLiteral("menuBar"));
    QVERIFY(menuBar != nullptr);
    QSignalSpy powerSpy(m_shell, &ShellState::powerActionInvoked);

    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});

    // 菜单项门控与 PowerModel 同源（已关机：启动可用、暂停不可用）。
    m_shell->selectDomain(QStringLiteral("win10"));
    QTRY_COMPARE(m_shell->activeVmPowerState(), QStringLiteral("shutoff"));
    QVariant startEnabled;
    QVariantMap startItem;
    startItem.insert(QStringLiteral("id"), QStringLiteral("start"));
    startItem.insert(QStringLiteral("power"), true);
    QVERIFY(QMetaObject::invokeMethod(menuBar, "itemEnabled",
                                      Q_RETURN_ARG(QVariant, startEnabled),
                                      Q_ARG(QVariant, startItem)));
    QCOMPARE(startEnabled.toBool(), powerActionEnabled(QStringLiteral("start")));
    QVERIFY(startEnabled.toBool());
    QVariant pauseEnabled;
    QVariantMap pauseItem;
    pauseItem.insert(QStringLiteral("id"), QStringLiteral("pause"));
    pauseItem.insert(QStringLiteral("power"), true);
    QVERIFY(QMetaObject::invokeMethod(menuBar, "itemEnabled",
                                      Q_RETURN_ARG(QVariant, pauseEnabled),
                                      Q_ARG(QVariant, pauseItem)));
    QCOMPARE(pauseEnabled.toBool(), powerActionEnabled(QStringLiteral("pause")));
    QVERIFY(!pauseEnabled.toBool());

    // 虚拟机›启动 → Shell.invokePowerAction("start", "win10")。
    QVERIFY(QMetaObject::invokeMethod(menuBar, "dispatch", Q_ARG(QVariant, QStringLiteral("start"))));
    QTRY_COMPARE(powerSpy.count(), 1);
    QCOMPARE(powerSpy.at(0).at(0).toString(), QStringLiteral("start"));
    QCOMPARE(powerSpy.at(0).at(1).toString(), QStringLiteral("win10"));

    // 运行中 VM：暂停 → pause；已暂停 → resume。
    m_shell->selectDomain(QStringLiteral("ubuntu"));
    QTRY_COMPARE(m_shell->activeVmPowerState(), QStringLiteral("running"));
    QVERIFY(QMetaObject::invokeMethod(menuBar, "dispatch", Q_ARG(QVariant, QStringLiteral("pause"))));
    QTRY_COMPARE(powerSpy.count(), 2);
    QCOMPARE(powerSpy.at(1).at(0).toString(), QStringLiteral("pause"));
    QCOMPARE(powerSpy.at(1).at(1).toString(), QStringLiteral("ubuntu"));

    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Paused, 2, 4096)});
    QTRY_COMPARE(m_shell->activeVmPowerState(), QStringLiteral("paused"));
    QVERIFY(QMetaObject::invokeMethod(menuBar, "dispatch", Q_ARG(QVariant, QStringLiteral("pause"))));
    QTRY_COMPARE(powerSpy.count(), 3);
    QCOMPARE(powerSpy.at(2).at(0).toString(), QStringLiteral("resume"));
    QCOMPARE(powerSpy.at(2).at(1).toString(), QStringLiteral("ubuntu"));

    // 虚拟机›关闭电源▸ → 复用 PowerMenu（同一 actions 模型）；危险项走全局确认。
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
    QTRY_COMPARE(m_shell->activeVmPowerState(), QStringLiteral("running"));
    QVERIFY(QMetaObject::invokeMethod(menuBar, "dispatch",
                                      Q_ARG(QVariant, QStringLiteral("shutdownMenu"))));
    QObject *menuPower = obj(QStringLiteral("menuPowerMenu"));
    QVERIFY2(menuPower != nullptr, "menu shutdown submenu should reuse PowerMenu");
    QTRY_VERIFY(menuPower->property("visible").toBool());
    QCOMPARE(menuPower->property("actions").value<QObject *>(),
             static_cast<QObject *>(m_shell->powerActions()));
    QCOMPARE(menuPower->property("vmName").toString(), QStringLiteral("ubuntu"));

    QObject *confirmDialog = obj(QStringLiteral("globalConfirmDialog"));
    QVERIFY(confirmDialog != nullptr);
    const int beforeDanger = powerSpy.count();
    QVERIFY(QMetaObject::invokeMethod(menuPower, "requestAction",
                                      Q_ARG(QVariant, QStringLiteral("forceoff")),
                                      Q_ARG(QVariant, true)));
    QTRY_VERIFY(confirmDialog->property("visible").toBool());
    QCOMPARE(confirmDialog->property("pendingActionId").toString(), QStringLiteral("forceoff"));
    QCOMPARE(powerSpy.count(), beforeDanger); // 确认前不执行
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("confirmOk")), "clicked"));
    QTRY_COMPARE(powerSpy.count(), beforeDanger + 1);
    QCOMPARE(powerSpy.last().at(0).toString(), QStringLiteral("forceoff"));
    QCOMPARE(powerSpy.last().at(1).toString(), QStringLiteral("ubuntu"));
    QTRY_VERIFY(!confirmDialog->property("visible").toBool());
}

void TestQmlMatrix::test_confirmForceOffSetting()
{
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
    m_shell->selectDomain(QStringLiteral("ubuntu"));
    QTRY_COMPARE(m_shell->activeVmPowerState(), QStringLiteral("running"));
    QSignalSpy powerSpy(m_shell, &ShellState::powerActionInvoked);
    QObject *confirmDialog = obj(QStringLiteral("globalConfirmDialog"));
    QObject *powerMenu = obj(QStringLiteral("powerMenu"));
    QObject *libraryPanel = obj(QStringLiteral("libraryPanel"));
    QVERIFY2(confirmDialog != nullptr && powerMenu != nullptr && libraryPanel != nullptr,
             "confirm dialog / power menu / library panel should exist");

    // 首选项开关：关闭「强制操作二次确认」→ 持久化到 AppConfig。
    QVERIFY(QMetaObject::invokeMethod(m_shell, "preferencesRequested"));
    QObject *prefs = obj(QStringLiteral("preferencesDialogHost"));
    QVERIFY(prefs != nullptr);
    QTRY_VERIFY(prefs->property("visible").toBool());
    QTRY_VERIFY(obj(QStringLiteral("prefConfirmForceOff")) != nullptr);
    QObject *sw = obj(QStringLiteral("prefConfirmForceOff"));
    QVERIFY(sw != nullptr);
    QVERIFY(sw->property("checked").toBool());
    sw->setProperty("checked", false);
    QTRY_VERIFY(!m_settings->confirmForceOff());
    {
        AppConfig fresh;
        if (fresh.available())
            QVERIFY2(!fresh.confirmForceOff(), "confirmForceOff should persist in AppConfig");
    }
    prefs->setProperty("visible", false);
    QTRY_VERIFY(!prefs->property("visible").toBool());

    // 关闭确认后：工具栏电源菜单危险项直接执行（不弹确认框）。
    const int before = powerSpy.count();
    QVERIFY(QMetaObject::invokeMethod(powerMenu, "requestAction",
                                      Q_ARG(QVariant, QStringLiteral("forceoff")),
                                      Q_ARG(QVariant, true)));
    QTRY_COMPARE(powerSpy.count(), before + 1);
    QCOMPARE(powerSpy.last().at(0).toString(), QStringLiteral("forceoff"));
    QCOMPARE(powerSpy.last().at(1).toString(), QStringLiteral("ubuntu"));
    QVERIFY(!confirmDialog->property("visible").toBool());

    // 库右键危险项同样直接执行。
    QVERIFY(QMetaObject::invokeMethod(libraryPanel, "triggerPower",
                                      Q_ARG(QVariant, QStringLiteral("forcereboot")),
                                      Q_ARG(QVariant, true)));
    QTRY_COMPARE(powerSpy.count(), before + 2);
    QCOMPARE(powerSpy.last().at(0).toString(), QStringLiteral("forcereboot"));
    QVERIFY(!confirmDialog->property("visible").toBool());

    // 恢复开启：危险项重新走全局确认（取消不执行）。
    sw->setProperty("checked", true);
    QTRY_VERIFY(m_settings->confirmForceOff());
    const int beforeConfirm = powerSpy.count();
    QVERIFY(QMetaObject::invokeMethod(powerMenu, "requestAction",
                                      Q_ARG(QVariant, QStringLiteral("forceoff")),
                                      Q_ARG(QVariant, true)));
    QTRY_VERIFY(confirmDialog->property("visible").toBool());
    QCOMPARE(powerSpy.count(), beforeConfirm);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("confirmCancel")), "clicked"));
    QTRY_VERIFY(!confirmDialog->property("visible").toBool());
}

void TestQmlMatrix::test_libraryVisibility()
{
    QObject *library = obj(QStringLiteral("libraryPanel"));
    QObject *collapse = obj(QStringLiteral("libraryCollapse"));
    QObject *menuBar = obj(QStringLiteral("menuBar"));
    QVERIFY2(library != nullptr && collapse != nullptr && menuBar != nullptr,
             "library panel controls should exist");

    // 初始可见。
    QVERIFY(m_shell->libraryVisible());
    QTRY_VERIFY(library->property("visible").toBool());

    // 入口 1：库标题栏折叠箭头 → toggleLibrary。
    QVERIFY(QMetaObject::invokeMethod(collapse, "clicked"));
    QTRY_VERIFY(!m_shell->libraryVisible());
    QTRY_VERIFY(!library->property("visible").toBool());

    // 入口 2：查看›显示/隐藏库（dispatch 入口）→ 状态同步恢复。
    QVERIFY(QMetaObject::invokeMethod(menuBar, "dispatch",
                                      Q_ARG(QVariant, QStringLiteral("toggleLibrary"))));
    QTRY_VERIFY(m_shell->libraryVisible());
    QTRY_VERIFY(library->property("visible").toBool());
}

void TestQmlMatrix::test_libraryTreeRendering()
{
    auto *win = qobject_cast<QQuickWindow *>(m_root);
    QVERIFY(win != nullptr);
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
    m_shell->selectDomain(QString());
    m_shell->setLibraryFilter(QString());
    m_shell->setLibraryVisible(true);
    QTRY_VERIFY(obj(QStringLiteral("libraryPanel")) != nullptr);
    QTRY_VERIFY(obj(QStringLiteral("libVm_ubuntu")) != nullptr);
    QTRY_VERIFY(obj(QStringLiteral("libVm_win10")) != nullptr);

    // 树行实际渲染文字：计算机 / 全部虚拟机 / VM 名称（delegate 用 modelData 读取）。
    QObject *machineRow = nullptr;
    QObject *machineLabel = nullptr;
    for (QObject *o : childrenByPrefix(QStringLiteral("libNode_machine_"))) {
        QObject *lbl = o->findChild<QObject *>(QStringLiteral("treeGroupLabel"));
        if (lbl && lbl->property("text").toString() == QStringLiteral("计算机")) {
            machineRow = o;
            machineLabel = lbl;
            break;
        }
    }
    QVERIFY2(machineRow != nullptr && machineLabel != nullptr, "machine root row should exist");

    QObject *ubuntuRow = obj(QStringLiteral("libVm_ubuntu"));
    QObject *ubuntuLabel = ubuntuRow->findChild<QObject *>(QStringLiteral("treeLabel"));
    QVERIFY(ubuntuLabel != nullptr);
    QCOMPARE(ubuntuLabel->property("text").toString(), QStringLiteral("ubuntu"));
    QObject *winRow = obj(QStringLiteral("libVm_win10"));
    QObject *winLabel = winRow->findChild<QObject *>(QStringLiteral("treeLabel"));
    QVERIFY(winLabel != nullptr);
    QCOMPARE(winLabel->property("text").toString(), QStringLiteral("win10"));

    bool foundAllFolder = false;
    for (QObject *o : childrenByPrefix(QStringLiteral("libNode_folder_"))) {
        QObject *lbl = o->findChild<QObject *>(QStringLiteral("treeGroupLabel"));
        if (lbl && lbl->property("text").toString() == QStringLiteral("全部虚拟机"))
            foundAllFolder = true;
    }
    QVERIFY2(foundAllFolder, "folder row 全部虚拟机 should be rendered");

    win->show();
    QVERIFY(QTest::qWaitForWindowExposed(win));
    QTest::qWait(150); // 等离屏窗口布局稳定后再取行坐标

    // 底部固定“新建文件夹”行已移除，改为右键菜单入口。
    QVERIFY2(obj(QStringLiteral("libNewFolderRow")) == nullptr,
             "bottom new-folder row should be removed");

    auto rowCenter = [this](const QString &name) -> QPoint {
        QObject *row = obj(name);
        auto *item = qobject_cast<QQuickItem *>(row);
        if (!item)
            return QPoint();
        return item->mapToScene(QPointF(item->width() / 2.0, item->height() / 2.0)).toPoint();
    };

    // 回归：点击文件夹行后委托不能跳回 y=0；再次点击可收起/展开，且不折叠其他分组。
    QObject *allFolderRow = obj(QStringLiteral("libNode_folder___all__"));
    QVERIFY2(allFolderRow != nullptr, "全部虚拟机 row object should exist");
    auto *allFolderItem = qobject_cast<QQuickItem *>(allFolderRow);
    QVERIFY(allFolderItem != nullptr && allFolderItem->y() > 0);
    QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, rowCenter(QStringLiteral("libNode_folder___all__")));
    QTRY_VERIFY(obj(QStringLiteral("libVm_ubuntu")) == nullptr);
    QVERIFY(!m_vm->isFolderExpanded(QStringLiteral("__all__")));
    allFolderRow = obj(QStringLiteral("libNode_folder___all__"));
    QVERIFY(allFolderRow != nullptr);
    allFolderItem = qobject_cast<QQuickItem *>(allFolderRow);
    QVERIFY2(allFolderItem != nullptr && allFolderItem->y() > 0,
             "folder row should keep its ListView position after click");
    QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, rowCenter(QStringLiteral("libNode_folder___all__")));
    QTRY_VERIFY(obj(QStringLiteral("libVm_ubuntu")) != nullptr);
    QVERIFY(m_vm->isFolderExpanded(QStringLiteral("__all__")));

    // 空白区域右键 → “新建文件夹…”菜单 → 打开新建文件夹对话框。
    QObject *blank = obj(QStringLiteral("libraryTreeBlank"));
    QVERIFY2(blank != nullptr, "tree blank right-click area should exist");
    auto *blankItem = qobject_cast<QQuickItem *>(blank);
    QVERIFY(blankItem != nullptr && blankItem->height() > 0);
    QTest::mouseClick(win, Qt::RightButton, Qt::NoModifier,
                      blankItem->mapToScene(QPointF(blankItem->width() / 2.0,
                                                    blankItem->height() / 2.0)).toPoint());
    QObject *treeMenu = obj(QStringLiteral("libraryTreeMenu"));
    QTRY_VERIFY(treeMenu != nullptr && treeMenu->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("libTreeAction_newFolder")) != nullptr);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("libTreeAction_newFolder")),
                                      "clicked"));
    QObject *newFolderDlg = obj(QStringLiteral("vmActionDialogHost"));
    QTRY_VERIFY(newFolderDlg != nullptr && newFolderDlg->property("visible").toBool());
    QCOMPARE(newFolderDlg->property("action").toString(), QStringLiteral("newFolder"));
    newFolderDlg->setProperty("visible", false);
    QTRY_VERIFY(!newFolderDlg->property("visible").toBool());

    // 单击行 → 选中 VM。
    QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, rowCenter(QStringLiteral("libVm_ubuntu")));
    QTRY_COMPARE(m_shell->selectedDomain(), QStringLiteral("ubuntu"));

    // 右键 → 库上下文菜单（含与工具栏同源的电源动作）。
    m_shell->selectDomain(QStringLiteral("win10"));
    QTest::mouseClick(win, Qt::RightButton, Qt::NoModifier, rowCenter(QStringLiteral("libVm_ubuntu")));
    QObject *ctx = obj(QStringLiteral("libraryContextMenu"));
    QTRY_VERIFY(ctx != nullptr && ctx->property("visible").toBool());
    QCOMPARE(m_shell->selectedDomain(), QStringLiteral("ubuntu"));
    QVERIFY(obj(QStringLiteral("libPowerAction_forceoff")) != nullptr);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("libraryPanel")), "closeContextMenu"));
    QTRY_VERIFY(!ctx->property("visible").toBool());

    // 搜索过滤：仅保留匹配行。
    m_shell->setLibraryFilter(QStringLiteral("win"));
    QTRY_VERIFY(!obj(QStringLiteral("libVm_ubuntu"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("libVm_win10"))->property("visible").toBool());
    m_shell->setLibraryFilter(QString());
    QTRY_VERIFY(obj(QStringLiteral("libVm_ubuntu"))->property("visible").toBool());

    // 双击行 → 打开 VM 标签。
    QTest::mouseDClick(win, Qt::LeftButton, Qt::NoModifier, rowCenter(QStringLiteral("libVm_ubuntu")));
    QTRY_VERIFY(obj(QStringLiteral("vmTabView")) != nullptr);
    QCOMPARE(m_shell->currentTab(), QStringLiteral("vm:ubuntu"));
    m_shell->closeTab(QStringLiteral("vm:ubuntu"));
    QTRY_COMPARE(m_shell->tabs().size(), 1);
}

void TestQmlMatrix::test_libraryFolderTreeActions()
{
    auto *win = qobject_cast<QQuickWindow *>(m_root);
    QVERIFY(win != nullptr);
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
    m_shell->setLibraryFilter(QString());
    m_shell->setLibraryVisible(true);
    QTest::qWait(80);

    const QString folderA = QStringLiteral("办公");
    const QString folderB = QStringLiteral("实验");
    QCOMPARE(m_vm->createFolder(folderA), QString());
    QCOMPARE(m_vm->createFolder(folderB), QString());
    m_vm->moveVmToFolder(QStringLiteral("win10"), folderA);
    m_vm->moveVmToFolder(QStringLiteral("ubuntu"), folderB);
    QTRY_VERIFY(obj(QStringLiteral("libNode_folder_") + folderA) != nullptr);
    QTRY_VERIFY(obj(QStringLiteral("libNode_folder_") + folderB) != nullptr);

    // 新建文件夹默认展开，且多个文件夹可同时展开（互不折叠）。
    QVERIFY(m_vm->isFolderExpanded(folderA));
    QVERIFY(m_vm->isFolderExpanded(folderB));
    QTRY_VERIFY(obj(QStringLiteral("libVm_") + folderA + QStringLiteral("_win10")) != nullptr);
    QTRY_VERIFY(obj(QStringLiteral("libVm_") + folderB + QStringLiteral("_ubuntu")) != nullptr);

    auto rowCenter = [this](const QString &name) -> QPoint {
        QObject *row = obj(name);
        auto *item = qobject_cast<QQuickItem *>(row);
        if (!item)
            return QPoint();
        return item->mapToScene(QPointF(item->width() / 2.0, item->height() / 2.0)).toPoint();
    };

    // 点击已展开文件夹 → 收起自身，不影响其他文件夹。
    QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier,
                      rowCenter(QStringLiteral("libNode_folder_") + folderA));
    QTRY_VERIFY(obj(QStringLiteral("libVm_") + folderA + QStringLiteral("_win10")) == nullptr);
    QVERIFY(!m_vm->isFolderExpanded(folderA));
    QVERIFY(m_vm->isFolderExpanded(folderB));
    QVERIFY2(obj(QStringLiteral("libVm_") + folderB + QStringLiteral("_ubuntu")) != nullptr,
             "collapsing one folder must not collapse another expanded folder");

    // 再次点击 → 重新展开。
    QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier,
                      rowCenter(QStringLiteral("libNode_folder_") + folderA));
    QTRY_VERIFY(obj(QStringLiteral("libVm_") + folderA + QStringLiteral("_win10")) != nullptr);
    QVERIFY(m_vm->isFolderExpanded(folderA));
    QVERIFY(m_vm->isFolderExpanded(folderB));

    // 点击另一个文件夹 → 折叠它自己，前一个保持展开。
    QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier,
                      rowCenter(QStringLiteral("libNode_folder_") + folderB));
    QTRY_VERIFY(obj(QStringLiteral("libVm_") + folderB + QStringLiteral("_ubuntu")) == nullptr);
    QVERIFY(m_vm->isFolderExpanded(folderA));
    QVERIFY(!m_vm->isFolderExpanded(folderB));
    QVERIFY2(obj(QStringLiteral("libVm_") + folderA + QStringLiteral("_win10")) != nullptr,
             "collapsing another folder must not collapse the first folder");

    // 右键文件夹：菜单应出现在指针右下方（不能被夹回 252px 库宽度内），
    // 并提供“新建虚拟机 / 新建子文件夹 / 删除文件夹”。
    QObject *folderARow = obj(QStringLiteral("libNode_folder_") + folderA);
    auto *folderAItem = qobject_cast<QQuickItem *>(folderARow);
    QVERIFY(folderAItem != nullptr);
    const QPointF clickLocal(folderAItem->width() * 0.7, folderAItem->height() / 2.0);
    QTest::mouseClick(win, Qt::RightButton, Qt::NoModifier,
                      folderAItem->mapToScene(clickLocal).toPoint());
    QObject *treeMenu = obj(QStringLiteral("libraryTreeMenu"));
    QTRY_VERIFY(treeMenu != nullptr && treeMenu->property("visible").toBool());
    auto *libraryItem = qobject_cast<QQuickItem *>(obj(QStringLiteral("libraryPanel")));
    QVERIFY(libraryItem != nullptr);
    const QPointF clickInRoot = libraryItem->mapFromScene(folderAItem->mapToScene(clickLocal));
    QVERIFY2(treeMenu->property("x").toDouble() >= clickInRoot.x() - 2.0,
             "context menu should open to the right of the pointer");
    QVERIFY2(treeMenu->property("y").toDouble() >= clickInRoot.y() - 2.0,
             "context menu should open below the pointer");
    QVERIFY2(treeMenu->property("x").toDouble() > 100.0,
             "context menu must not be clamped inside the 252px library");
    QObject *newVmAction = obj(QStringLiteral("libTreeAction_newVm"));
    QVERIFY(newVmAction != nullptr && newVmAction->property("visible").toBool());
    QObject *newSubFolderAction = obj(QStringLiteral("libTreeAction_newFolder"));
    QVERIFY(newSubFolderAction != nullptr && newSubFolderAction->property("visible").toBool());

    // 右键 → 新建虚拟机：向导应预选该文件夹。
    QVERIFY(QMetaObject::invokeMethod(newVmAction, "clicked"));
    QObject *wizard = obj(QStringLiteral("createWizardHost"));
    QTRY_VERIFY(wizard != nullptr && wizard->property("visible").toBool());
    QCOMPARE(m_wizardCtl->folder(), folderA);
    wizard->setProperty("visible", false);
    QTRY_VERIFY(!wizard->property("visible").toBool());

    // 右键 → 新建子文件夹：对话框带父文件夹，创建后嵌套显示在父文件夹下。
    QTest::mouseClick(win, Qt::RightButton, Qt::NoModifier,
                      rowCenter(QStringLiteral("libNode_folder_") + folderA));
    QTRY_VERIFY(treeMenu != nullptr && treeMenu->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("libTreeAction_newFolder")), "clicked"));
    QObject *actionDlg = obj(QStringLiteral("vmActionDialogHost"));
    QTRY_VERIFY(actionDlg != nullptr && actionDlg->property("visible").toBool());
    QCOMPARE(actionDlg->property("action").toString(), QStringLiteral("newFolder"));
    QCOMPARE(actionDlg->property("parentFolder").toString(), folderA);
    const QString childFolder = QStringLiteral("子目录");
    obj(QStringLiteral("vmActionFolderName"))->setProperty("text", childFolder);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("vmActionConfirm")), "clicked"));
    QTRY_VERIFY(!actionDlg->property("visible").toBool());
    QTRY_VERIFY(obj(QStringLiteral("libNode_folder_") + childFolder) != nullptr);

    auto *model = qobject_cast<VmListModel *>(m_vm->model());
    QVERIFY(model != nullptr);
    bool childParentOk = false;
    for (const vmorg::Folder &f : model->organization().folders) {
        if (f.name == childFolder && f.parent == folderA)
            childParentOk = true;
    }
    QVERIFY2(childParentOk, "subfolder should persist parent folder");

    // 子文件夹默认展开，虚拟机可归类到子文件夹；父文件夹收起只影响自身子树。
    m_vm->moveVmToFolder(QStringLiteral("ubuntu"), childFolder);
    QTRY_VERIFY(obj(QStringLiteral("libVm_") + childFolder + QStringLiteral("_ubuntu")) != nullptr);
    QObject *childRow = obj(QStringLiteral("libNode_folder_") + childFolder);
    auto *childItem = qobject_cast<QQuickItem *>(childRow);
    auto *parentRowNow = qobject_cast<QQuickItem *>(obj(QStringLiteral("libNode_folder_") + folderA));
    QVERIFY(childItem != nullptr && parentRowNow != nullptr);
    QVERIFY(childItem->y() > parentRowNow->y());
    QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier,
                      rowCenter(QStringLiteral("libNode_folder_") + childFolder));
    QTRY_VERIFY(obj(QStringLiteral("libVm_") + childFolder + QStringLiteral("_ubuntu")) == nullptr);
    QVERIFY(!m_vm->isFolderExpanded(childFolder));
    QVERIFY(m_vm->isFolderExpanded(folderA));
    QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier,
                      rowCenter(QStringLiteral("libNode_folder_") + childFolder));
    QTRY_VERIFY(obj(QStringLiteral("libVm_") + childFolder + QStringLiteral("_ubuntu")) != nullptr);

    // 同名规则：同一父级下重名仍拒绝；不同父级下允许同名（文件管理器语义）。
    QVERIFY2(!m_vm->createFolder(folderA).isEmpty(),
             "top-level duplicate sibling folder name should still be rejected");
    const QString dupName = folderB; // 顶层已有“实验”，在 folderA 下再建“实验”应当允许
    QVERIFY2(m_vm->createFolderIn(dupName, folderA).isEmpty(),
             "same folder name under a different parent should be allowed");
    QVERIFY2(!m_vm->createFolderIn(dupName, folderA).isEmpty(),
             "duplicate sibling under the same parent should be rejected");
    QString dupId;
    for (const vmorg::Folder &f : model->organization().folders) {
        if (f.name == dupName && f.parent == folderA)
            dupId = vmorg::folderId(f);
    }
    QVERIFY2(!dupId.isEmpty() && dupId != dupName, "duplicate name needs a unique folder id");
    QTRY_VERIFY(obj(QStringLiteral("libNode_folder_") + dupId) != nullptr);
    QObject *dupLabel = obj(QStringLiteral("libNode_folder_") + dupId)
                            ->findChild<QObject *>(QStringLiteral("treeGroupLabel"));
    QVERIFY(dupLabel != nullptr);
    QCOMPARE(dupLabel->property("text").toString(), dupName);
    QVERIFY2(obj(QStringLiteral("libNode_folder_") + folderB) != nullptr,
             "existing top-level folder with the same name must remain intact");

    // 右键用户文件夹 → 删除文件夹 → 二次确认（递归包含子文件夹与虚拟机统计）。
    QTest::mouseClick(win, Qt::RightButton, Qt::NoModifier,
                      rowCenter(QStringLiteral("libNode_folder_") + folderA));
    QTRY_VERIFY(treeMenu != nullptr && treeMenu->property("visible").toBool());
    QObject *deleteAction = obj(QStringLiteral("libTreeAction_deleteFolder"));
    QVERIFY(deleteAction != nullptr);
    QVERIFY(QMetaObject::invokeMethod(deleteAction, "clicked"));
    QObject *confirm = obj(QStringLiteral("libraryFolderDeleteConfirm"));
    QTRY_VERIFY(confirm != nullptr && confirm->property("visible").toBool());
    const QString confirmText = confirm->property("message").toString();
    QVERIFY(confirmText.contains(folderA));
    QVERIFY2(confirmText.contains(QStringLiteral("子文件夹")), "confirmation should mention subfolders");
    QVERIFY2(confirmText.contains(QStringLiteral("虚拟机")), "confirmation should mention VMs");
    QObject *confirmOk = confirm->findChild<QObject *>(QStringLiteral("confirmOk"));
    QVERIFY(confirmOk != nullptr);
    QVERIFY(QMetaObject::invokeMethod(confirmOk, "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("libNode_folder_") + folderA) == nullptr);
    QTRY_VERIFY(obj(QStringLiteral("libNode_folder_") + childFolder) == nullptr);
    QTRY_VERIFY(obj(QStringLiteral("libNode_folder_") + dupId) == nullptr);
    QTRY_VERIFY(!confirm->property("visible").toBool());
    QVERIFY2(obj(QStringLiteral("libNode_folder_") + folderB) != nullptr,
             "deleting one branch must not remove a same-named folder in another branch");

    const vmorg::Data org = model->organization();
    bool folderFound = false;
    for (const vmorg::Folder &f : org.folders) {
        if (f.name == folderA || f.name == childFolder)
            folderFound = true;
    }
    QVERIFY2(!folderFound, "deleted folder subtree should be removed from organization");
    QVERIFY2(!org.assignments.contains(QStringLiteral("win10")),
             "VM in deleted folder should move back to uncategorized without being deleted");
    QVERIFY2(!org.assignments.contains(QStringLiteral("ubuntu")),
             "VM in deleted subfolder should move back to uncategorized without being deleted");
    QStringList remaining = model->domainNames();
    QVERIFY(remaining.contains(QStringLiteral("win10")));
    QVERIFY(remaining.contains(QStringLiteral("ubuntu")));
    QVERIFY(!m_vm->isFolderExpanded(folderA));
    QVERIFY(!m_vm->isFolderExpanded(childFolder));

    // 清理另一个测试文件夹，避免影响其他用例。
    QCOMPARE(m_vm->removeFolder(folderB), QString());
    QTRY_VERIFY(obj(QStringLiteral("libNode_folder_") + folderB) == nullptr);
}

void TestQmlMatrix::test_libraryTreeDragDropToFolder()
{
    // 回归（2.0.18 真机反馈）：库树中把虚拟机拖到自建文件夹上无法归类。
    // 此前 Drag.active/mimeData 挂在 MouseArea（该 item 不随 drag.target 移动），
    // QML 内部拖拽的 DropArea 命中跟随携带 Drag.active 的 item 位置——它从未移动，
    // 文件夹行的 DropArea 永远收不到 drop。修复后 Drag 附加属性移到被拖动的 rowItem。
    // 本用例用真实鼠标序列（press → 分步 move → release）驱动 QML 拖拽链路。
    auto *win = qobject_cast<QQuickWindow *>(m_root);
    QVERIFY(win != nullptr);
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
    m_shell->setLibraryFilter(QString());
    m_shell->setLibraryVisible(true);
    QTRY_VERIFY(obj(QStringLiteral("libVm_ubuntu")) != nullptr);

    const QString folder = QStringLiteral("工作");
    // 测试数据目录跨运行持久：先幂等清理上次残留（文件夹/归属），再建新。
    m_vm->moveVmToFolder(QStringLiteral("ubuntu"), QString());
    m_vm->removeFolder(folder);
    QCOMPARE(m_vm->createFolder(folder), QString());
    QTRY_VERIFY(obj(QStringLiteral("libNode_folder_") + folder) != nullptr);

    auto rowCenter = [this](const QString &name) -> QPoint {
        QObject *row = obj(name);
        auto *item = qobject_cast<QQuickItem *>(row);
        if (!item)
            return QPoint();
        return item->mapToScene(QPointF(item->width() / 2.0, item->height() / 2.0)).toPoint();
    };
    const QPoint from = rowCenter(QStringLiteral("libVm_ubuntu"));
    const QPoint to = rowCenter(QStringLiteral("libNode_folder_") + folder);
    QVERIFY(from != QPoint() && to != QPoint());
    QVERIFY2(from != to, "drag source and target must be distinct rows");

    QTest::mousePress(win, Qt::LeftButton, Qt::NoModifier, from);
    QTest::qWait(60);
    for (int i = 1; i <= 8; ++i) {
        QTest::mouseMove(win, from + (to - from) * i / 8);
        QTest::qWait(40);
    }
    QTest::mouseRelease(win, Qt::LeftButton, Qt::NoModifier, to);
    QTest::qWait(120);

    // 归类落库：assignments 指向文件夹，且树中出现文件夹内的 VM 行。
    auto *model = qobject_cast<VmListModel *>(m_vm->model());
    QVERIFY(model != nullptr);
    const vmorg::Data org = model->organization();
    QVERIFY2(org.assignments.value(QStringLiteral("ubuntu")) == folder,
             "dropping a VM row onto a folder must assign it to that folder");
    QTRY_VERIFY(obj(QStringLiteral("libVm_") + folder + QStringLiteral("_ubuntu")) != nullptr);

    // 清理，避免影响其他用例。
    m_vm->moveVmToFolder(QStringLiteral("ubuntu"), QString());
    QCOMPARE(m_vm->removeFolder(folder), QString());
}

void TestQmlMatrix::test_qmlInternalDragProbe()
{
    // 最小 QML 内部拖拽探针：验证 QTest 鼠标序列能否驱动 Drag/DropArea 链路。
    // 若本用例失败而真机拖拽正常，说明 offscreen+QTest 无法驱动内部拖拽（测试方法限制）。
    QVERIFY(m_engine != nullptr);
    QTemporaryDir probeDir;
    const QString probePath = probeDir.filePath(QStringLiteral("dragprobe.qml"));
    {
        QFile f(probePath);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(R"QML(
import QtQuick 2.15
Item {
    id: root
    width: 500; height: 200
    property string droppedText: ""
    property bool entered: false
    property int pressCount: 0
    property int moveCount: 0
    property bool dragActive: false
    property bool dragSeenActive: false
    property bool attachedSeenActive: false
    property int attachedActiveEvents: 0
    property int enterEvents: 0
    property int dropAreaMoves: 0
    property int dropEvents: 0
    property real srcMaxX: 30
    property point finalPos: "0,0"
    Rectangle {
        id: src
        x: 30; y: 80; width: 40; height: 40; color: "red"
        // 桥接属性有 NOTIFY：Drag.active 绑定它，变化会走 setActive -> start() -> DropArea 投递。
        property bool held: false
        onXChanged: root.srcMaxX = Math.max(root.srcMaxX, x)
        Drag.active: src.held
        Drag.mimeData: { "text/plain": "probe-vm" }
        Drag.onActiveChanged: {
            root.attachedActiveEvents += 1;
            if (Drag.active) root.attachedSeenActive = true;
        }
        MouseArea {
            id: ma
            anchors.fill: parent
            drag.target: src
            drag.threshold: 5
            onPressed: (mouse) => root.pressCount += 1
            onPositionChanged: (mouse) => {
                root.moveCount += 1;
                root.dragActive = ma.drag.active;
                if (ma.drag.active) root.dragSeenActive = true;
                src.held = ma.drag.active;
            }
            onReleased: (mouse) => {
                root.dragActive = ma.drag.active;
                src.Drag.drop();   // 内部拖拽不会自动投递 drop，必须显式调用
                src.held = false;
            }
        }
    }
    Rectangle {
        x: 340; y: 60; width: 80; height: 80; color: "blue"
        DropArea {
            anchors.fill: parent
            onEntered: { root.entered = true; root.enterEvents += 1 }
            onPositionChanged: root.dropAreaMoves += 1
            onDropped: function(drop) {
                root.dropEvents += 1;
                root.droppedText = drop.text;
                console.log("PROBE onDropped text=", drop.text, "formats=", drop.hasText);
            }
        }
    }
}
)QML");
    }
    QQmlComponent comp(m_engine, QUrl::fromLocalFile(probePath));
    QTRY_COMPARE(comp.status(), QQmlComponent::Ready);
    if (comp.isError())
        QFAIL(qPrintable(comp.errorString()));
    std::unique_ptr<QObject> probeRoot(comp.create());
    QVERIFY(probeRoot != nullptr);
    auto *win = qobject_cast<QQuickWindow *>(m_root);
    QVERIFY(win != nullptr);
    QQuickItem *probeItem = qobject_cast<QQuickItem *>(probeRoot.get());
    QVERIFY(probeItem != nullptr);
    probeItem->setParentItem(win->contentItem());
    probeItem->setSize(QSizeF(win->width(), win->height()));
    QTest::qWait(50);

    // 探针内固定布局：src 位于 (30,80)-(70,120)，dst 位于 (400,60)-(480,140)。
    // QTest::mouseMove 合成的 move 事件不带按键状态（NoButton），MouseArea 视为
    // 悬停移动、drag 永不激活。改用 sendEvent 投递带 LeftButton 的完整
    // press/move/release 序列（press 的 button 参数必须是 LeftButton）。
    const QPoint from(50, 100);
    const QPoint to(440, 100);
    auto sendMouse = [win](QEvent::Type type, const QPoint &p,
                           Qt::MouseButton button, Qt::MouseButtons buttons) {
        QMouseEvent me(type, QPointF(p), QPointF(p), button, buttons, Qt::NoModifier);
        QCoreApplication::sendEvent(win, &me);
        QTest::qWait(20);
    };
    sendMouse(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
    QTest::qWait(60);
    for (int i = 1; i <= 10; ++i) {
        sendMouse(QEvent::MouseMove, from + (to - from) * i / 10,
                  Qt::NoButton, Qt::LeftButton);
        QTest::qWait(40);
    }
    sendMouse(QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
    QTest::qWait(100);

    qWarning() << "PROBE pressCount=" << probeRoot->property("pressCount").toInt()
               << "moveCount=" << probeRoot->property("moveCount").toInt()
               << "dragActive=" << probeRoot->property("dragActive").toBool() << "dragSeenActive=" << probeRoot->property("dragSeenActive").toBool()
               << "attachedSeenActive=" << probeRoot->property("attachedSeenActive").toBool()
               << "attachedActiveEvents=" << probeRoot->property("attachedActiveEvents").toInt()
               << "finalPos=" << probeRoot->property("finalPos").toPointF()
               << "enterEvents=" << probeRoot->property("enterEvents").toInt()
               << "srcMaxX=" << probeRoot->property("srcMaxX").toReal()
               << "dropEvents=" << probeRoot->property("dropEvents").toInt()
               << "dropAreaMoves=" << probeRoot->property("dropAreaMoves").toInt()
               << "entered=" << probeRoot->property("entered").toBool()
               << "droppedText=" << probeRoot->property("droppedText").toString();

    // 内部拖拽（dragType 默认 Internal）的 QQuickDragMimeData 不携带
    // Drag.mimeData（drop.text 为空是 Qt 预期行为），数据须经 drop.source 传递——
    // 该语义的端到端验证在 test_libraryTreeDragDropToFolder。本探针验证投递链路。
    QVERIFY2(probeRoot->property("entered").toBool(), "DropArea should receive drag enter");
    QVERIFY2(probeRoot->property("dropEvents").toInt() >= 1, "DropArea should receive drop");
    probeItem->setParentItem(nullptr);
}

void TestQmlMatrix::test_libraryResizableAndAdaptive()
{
    auto *win = qobject_cast<QQuickWindow *>(m_root);
    QVERIFY(win != nullptr);
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192)});
    m_shell->setLibraryVisible(true);
    QTest::qWait(80);

    auto *lib = qobject_cast<QQuickItem *>(obj(QStringLiteral("libraryPanel")));
    auto *ws = qobject_cast<QQuickItem *>(obj(QStringLiteral("workspaceTabs")));
    auto *splitter = qobject_cast<QQuickItem *>(obj(QStringLiteral("librarySplitter")));
    QVERIFY2(lib != nullptr && ws != nullptr && splitter != nullptr,
             "library, splitter and workspace should exist");
    QVERIFY(splitter->isVisible());
    QCOMPARE(m_shell->libraryWidth(), 252);
    const qreal wsBefore = ws->width();
    const qreal totalBefore = lib->width() + ws->width();

    // 调整库宽度：右侧工作区自适应增减，总宽度保持稳定。
    m_shell->setLibraryWidth(340);
    QTRY_COMPARE(qRound(lib->width()), 340);
    QTRY_VERIFY(ws->width() < wsBefore - 50.0);
    QVERIFY2(qAbs((lib->width() + ws->width()) - totalBefore) < 2.0,
             "workspace should adapt to library width changes");
    QCOMPARE(m_shell->libraryWidth(), 340);

    // 宽度上下限。
    m_shell->setLibraryWidth(50);
    QCOMPARE(m_shell->libraryWidth(), 200);
    QTRY_COMPARE(qRound(lib->width()), 200);
    m_shell->setLibraryWidth(999);
    QCOMPARE(m_shell->libraryWidth(), 480);
    QTRY_COMPARE(qRound(lib->width()), 480);
    m_shell->setLibraryWidth(252);
    QTRY_COMPARE(qRound(lib->width()), 252);

    // 鼠标拖拽分割条调整宽度。
    QTest::qWait(50);
    splitter = qobject_cast<QQuickItem *>(obj(QStringLiteral("librarySplitter")));
    QVERIFY(splitter != nullptr);
    const QPoint start = splitter->mapToScene(QPointF(splitter->width() / 2.0,
                                                      splitter->height() / 2.0)).toPoint();
    QTest::mousePress(win, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(win, start + QPoint(40, 0));
    QTest::mouseMove(win, start + QPoint(70, 0));
    QTest::mouseRelease(win, Qt::LeftButton, Qt::NoModifier, start + QPoint(70, 0));
    QTRY_VERIFY2(m_shell->libraryWidth() > 282,
                 "dragging splitter should widen the library");
    m_shell->setLibraryWidth(252);
    QTRY_COMPARE(qRound(lib->width()), 252);
}

void TestQmlMatrix::test_tabsRules()
{
    m_shell->activateTab(QStringLiteral("home"));
    m_shell->selectDomain(QString());
    QTRY_VERIFY(obj(QStringLiteral("homeView")) != nullptr);

    // 主页常驻不可关。
    QCOMPARE(m_shell->tabs().size(), 1);
    {
        const QVariantMap home = m_shell->tabs().at(0).toMap();
        QCOMPARE(home.value(QStringLiteral("tabId")).toString(), QStringLiteral("home"));
        QCOMPARE(home.value(QStringLiteral("closable")).toBool(), false);
    }

    // 运行中 VM：打开标签幂等。
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
    m_shell->selectDomain(QStringLiteral("ubuntu"));
    QTRY_COMPARE(m_shell->activeVmPowerState(), QStringLiteral("running"));
    const QString powerBeforeClose = m_shell->activeVmPowerState();

    m_shell->openVmTab(QStringLiteral("ubuntu"));
    QTRY_COMPARE(m_shell->tabs().size(), 2);
    QCOMPARE(m_shell->currentTab(), QStringLiteral("vm:ubuntu"));
    QTRY_VERIFY(obj(QStringLiteral("vmTabView")) != nullptr);
    QTRY_COMPARE(obj(QStringLiteral("vmTabView"))->property("domain").toString(),
                 QStringLiteral("ubuntu"));

    m_shell->openVmTab(QStringLiteral("ubuntu"));
    QCOMPARE(m_shell->tabs().size(), 2); // 幂等，不重复

    // 关闭主页无效（常驻）。
    m_shell->closeTab(QStringLiteral("home"));
    QCOMPARE(m_shell->tabs().size(), 2);

    // 关闭 VM 标签：不改变 VM 电源状态；当前标签回主页。
    m_shell->closeTab(QStringLiteral("vm:ubuntu"));
    QTRY_COMPARE(m_shell->tabs().size(), 1);
    QCOMPARE(m_shell->currentTab(), QStringLiteral("home"));
    QCOMPARE(m_shell->activeVmPowerState(), powerBeforeClose);
    QVERIFY(m_shell->powerActions()->data(m_shell->powerActions()->index(0, 0),
                                          PowerModel::ItemIdRole).isValid());
    auto *model = qobject_cast<VmListModel *>(m_vm->model());
    QVERIFY(model != nullptr);
    QCOMPARE(model->rowCount(), 2);
    // VM 电源态在模型里仍为运行中（关闭标签只是关显示）。
    const int ubuntuRow = model->rowOf(QStringLiteral("ubuntu"));
    QCOMPARE(model->data(model->index(ubuntuRow, 0), VmListModel::StateRole).toString(),
             QStringLiteral("running"));
    QTRY_VERIFY(obj(QStringLiteral("homeView")) != nullptr);

    // 工具标签各至多一个（单例）：重复 openToolTab 不新增。
    m_shell->openToolTab(QStringLiteral("env"));
    QCOMPARE(m_shell->tabs().size(), 2);
    QCOMPARE(m_shell->currentTab(), QStringLiteral("tool:env"));
    QTRY_VERIFY(obj(QStringLiteral("envManagerView")) != nullptr);
    m_shell->openToolTab(QStringLiteral("env"));
    QCOMPARE(m_shell->tabs().size(), 2);
    m_shell->openToolTab(QStringLiteral("iso"));
    QCOMPARE(m_shell->tabs().size(), 3);
    QCOMPARE(m_shell->currentTab(), QStringLiteral("tool:iso"));

    // 复位工作区到主页并关闭工具标签。
    m_shell->closeTab(QStringLiteral("tool:env"));
    m_shell->closeTab(QStringLiteral("tool:iso"));
    QTRY_COMPARE(m_shell->tabs().size(), 1);
    QCOMPARE(m_shell->currentTab(), QStringLiteral("home"));
}

void TestQmlMatrix::test_tabBarRendering()
{
    auto *win = qobject_cast<QQuickWindow *>(m_root);
    QVERIFY(win != nullptr);
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
    m_shell->activateTab(QStringLiteral("home"));
    m_shell->openVmTab(QStringLiteral("ubuntu"));
    QTRY_VERIFY(obj(QStringLiteral("tab_vm:ubuntu")) != nullptr);

    // 标签文字实际渲染：主页 / ubuntu。
    QObject *homeTab = obj(QStringLiteral("tab_home"));
    QObject *vmTab = obj(QStringLiteral("tab_vm:ubuntu"));
    QVERIFY2(homeTab != nullptr && vmTab != nullptr, "tab delegates should be instantiated");
    QObject *homeLabel = homeTab->findChild<QObject *>(QStringLiteral("tabLabel"));
    QObject *vmLabel = vmTab->findChild<QObject *>(QStringLiteral("tabLabel"));
    QVERIFY(homeLabel != nullptr && vmLabel != nullptr);
    QCOMPARE(homeLabel->property("text").toString(), QStringLiteral("主页"));
    QCOMPARE(vmLabel->property("text").toString(), QStringLiteral("ubuntu"));

    // 主页不可关闭；VM 标签显示关闭按钮。
    QObject *homeClose = homeTab->findChild<QObject *>(QStringLiteral("tabClose"));
    QObject *vmClose = vmTab->findChild<QObject *>(QStringLiteral("tabClose"));
    QVERIFY(homeClose != nullptr && vmClose != nullptr);
    QVERIFY(!homeClose->property("visible").toBool());
    QVERIFY(vmClose->property("visible").toBool());

    // 点击标签上的关闭按钮 → 关闭标签、回主页、不改电源。
    const QString powerBefore = m_shell->activeVmPowerState();
    QVERIFY(QMetaObject::invokeMethod(vmClose, "clicked"));
    QTRY_COMPARE(m_shell->tabs().size(), 1);
    QCOMPARE(m_shell->currentTab(), QStringLiteral("home"));
    QCOMPARE(m_shell->activeVmPowerState(), powerBefore);

    // 工具标签渲染文字。
    m_shell->openToolTab(QStringLiteral("env"));
    QTRY_VERIFY(obj(QStringLiteral("tab_tool:env")) != nullptr);
    QObject *envTab = obj(QStringLiteral("tab_tool:env"));
    QObject *envLabel = envTab->findChild<QObject *>(QStringLiteral("tabLabel"));
    QVERIFY(envLabel != nullptr);
    QCOMPARE(envLabel->property("text").toString(), QStringLiteral("环境管家"));

    // 点击「主页」标签切回主页（Repeater 模型更新后重新取当前标签对象）。
    win->show();
    QVERIFY(QTest::qWaitForWindowExposed(win));
    QTest::qWait(150);
    auto *homeTabItem = qobject_cast<QQuickItem *>(obj(QStringLiteral("tab_home")));
    QVERIFY(homeTabItem != nullptr);
    QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier,
                      homeTabItem->mapToScene(QPointF(100, 30)).toPoint());
    QTRY_COMPARE(m_shell->currentTab(), QStringLiteral("home"));
    QTRY_VERIFY(obj(QStringLiteral("homeView")) != nullptr);

    m_shell->closeTab(QStringLiteral("tool:env"));
    QTRY_COMPARE(m_shell->tabs().size(), 1);
}

void TestQmlMatrix::test_envReadyToggle()
{
    m_shell->activateTab(QStringLiteral("home"));
    QTRY_VERIFY(obj(QStringLiteral("homeView")) != nullptr);

    // envReady=true：主页不渲染副标题与环境提示条（不可见/不存在）。
    m_shell->setEnvReady(true);
    m_shell->setEnvMissingCount(0);
    QCoreApplication::processEvents();
    {
        QObject *subtitle = obj(QStringLiteral("homeWelcomeSubtitle"));
        QObject *strip = obj(QStringLiteral("envStrip"));
        QVERIFY(subtitle == nullptr || !subtitle->property("visible").toBool());
        QVERIFY(strip == nullptr || !strip->property("visible").toBool());
    }
    QTRY_COMPARE(obj(QStringLiteral("envChipText")) != nullptr
                     ? obj(QStringLiteral("envChipText"))->property("text").toString() : QString(),
                 QStringLiteral("环境就绪"));
    QVERIFY(obj(QStringLiteral("homeWelcomeTitle")) != nullptr);

    // envMissingCount>0：显示黄色警示条（含缺失项数与一键安装入口），副标题出现，chip 同步。
    m_shell->setEnvReady(false);
    m_shell->setEnvMissingCount(3);
    QTRY_VERIFY(obj(QStringLiteral("envStrip")) != nullptr
                && obj(QStringLiteral("envStrip"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("envInstallButton")) != nullptr);
    QVERIFY(obj(QStringLiteral("envOpenManagerButton")) != nullptr);
    QVERIFY2(obj(QStringLiteral("envStripText"))->property("text").toString().contains(QStringLiteral("3")),
             "env strip must mention missing count");
    QTRY_VERIFY(obj(QStringLiteral("homeWelcomeSubtitle")) != nullptr
                && obj(QStringLiteral("homeWelcomeSubtitle"))->property("visible").toBool());
    QVERIFY2(obj(QStringLiteral("envChipText"))->property("text").toString().contains(QStringLiteral("3")),
             "toolbar env chip must reflect missing count");

    // 恢复就绪：警示条与副标题隐藏，chip 恢复。
    m_shell->setEnvReady(true);
    m_shell->setEnvMissingCount(0);
    QTRY_VERIFY(obj(QStringLiteral("envStrip")) != nullptr
                && !obj(QStringLiteral("envStrip"))->property("visible").toBool());
    QTRY_COMPARE(obj(QStringLiteral("envChipText"))->property("text").toString(),
                 QStringLiteral("环境就绪"));
}


static libvirtdata::DomainDetail makeQmlDetail(const QString &name, vmstate::PowerState state)
{
    libvirtdata::DomainDetail detail;
    detail.name = name;
    detail.uuid = QStringLiteral("aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee");
    detail.state = state;
    detail.vcpu = 2;
    detail.memoryMiB = 2048;
    detail.uefi = false;
    detail.autostart = false;
    detail.note = QStringLiteral("p3 note");
    detail.videoModel = QStringLiteral("qxl");
    detail.bootOrder = QStringList{QStringLiteral("hd"), QStringLiteral("cdrom"),
                                   QStringLiteral("network")};
    detail.snapshotCount = 1;
    detail.spice = true;
    detail.spiceListen = QStringLiteral("127.0.0.1");
    detail.spicePort = 5900;
    libvirtdata::DiskInfo disk;
    disk.target = QStringLiteral("vda");
    disk.bus = QStringLiteral("virtio");
    disk.device = QStringLiteral("disk");
    disk.format = QStringLiteral("qcow2");
    disk.path = QStringLiteral("/var/lib/libvirt/images/ubuntu.qcow2");
    disk.capacityGiB = 60;
    disk.allocationGiB = 20;
    detail.disks << disk;
    libvirtdata::NicInfo nic;
    nic.mac = QStringLiteral("52:54:00:aa:bb:cc");
    nic.model = QStringLiteral("virtio");
    nic.type = QStringLiteral("network");
    nic.source = QStringLiteral("default");
    detail.nics << nic;
    return detail;
}

static libvirtdata::SnapshotInfo makeQmlSnapshot(const QString &name, const QString &parent,
                                                 bool current, bool includesMemory)
{
    libvirtdata::SnapshotInfo info;
    info.name = name;
    info.description = QStringLiteral("desc-") + name;
    info.parent = parent;
    info.current = current;
    info.includesMemory = includesMemory;
    info.createdAt = QDateTime::fromString(QStringLiteral("2026-12-17 10:00:00"),
                                           QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    return info;
}

void TestQmlMatrix::test_configDialog()
{
    m_shell->selectDomain(QStringLiteral("ubuntu"));
    m_shell->activateTab(QStringLiteral("home"));

    // 入口：Shell.configRequested()（工具栏/菜单/标签/右键共用）打开模态并加载当前选中 VM。
    QVERIFY(QMetaObject::invokeMethod(m_shell, "configRequested"));
    QObject *configDialogHost = obj(QStringLiteral("configDialogHost"));
    QVERIFY(configDialogHost != nullptr);
    QTRY_VERIFY(configDialogHost->property("visible").toBool());
    QCOMPARE(m_configCtl->domain(), QStringLiteral("ubuntu"));

    // 注入详情（运行中）与快照：硬件/选项两页签与 7 个设备项均可达。
    m_libvirt->domainDetailReady(QStringLiteral("ubuntu"),
                                 makeQmlDetail(QStringLiteral("ubuntu"),
                                               vmstate::PowerState::Running));
    m_libvirt->snapshotsReady(QStringLiteral("ubuntu"),
                              QVector<libvirtdata::SnapshotInfo>{
                                  makeQmlSnapshot(QStringLiteral("s1"), QString(), true, true)});
    QTRY_VERIFY(m_configCtl->loaded());

    QObject *tabHardware = obj(QStringLiteral("configTabHardware"));
    QObject *tabOptions = obj(QStringLiteral("configTabOptions"));
    QVERIFY2(tabHardware != nullptr && tabOptions != nullptr, "hardware/options tabs should exist");
    QVERIFY(tabHardware->property("checked").toBool());

    const QStringList hardwareKeys{QStringLiteral("memory"), QStringLiteral("cpu"),
                                   QStringLiteral("disk"), QStringLiteral("cdrom"),
                                   QStringLiteral("network"), QStringLiteral("display"),
                                   QStringLiteral("boot")};
    for (const QString &key : hardwareKeys) {
        QVERIFY2(obj(QStringLiteral("configNav_") + key) != nullptr,
                 qPrintable(QStringLiteral("missing hardware nav ") + key));
    }
    QVERIFY(obj(QStringLiteral("configNav_memory"))->property("checked").toBool());

    // 默认子页：内存——独立 ScrollView、FormGrid、SpinBox 绑定待应用值。
    QObject *computeScroll = obj(QStringLiteral("computeSectionScroll"));
    QVERIFY2(computeScroll != nullptr && computeScroll->property("visible").toBool(),
             "memory section ScrollView should be visible");
    QVERIFY(obj(QStringLiteral("memorySpin")) != nullptr);
    QCOMPARE(obj(QStringLiteral("memorySpin"))->property("value").toInt(), 2048);
    // 单位选择器位于输入框之后，切换 GB 仅改变显示值，不改变内存实际大小。
    QVERIFY(obj(QStringLiteral("memoryUnitCombo")) != nullptr);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("memoryUnitCombo")), "activated",
                                      Q_ARG(int, 1)));
    QTRY_COMPARE(obj(QStringLiteral("memorySpin"))->property("unit").toString(),
                 QStringLiteral("GB"));
    QTRY_COMPARE(obj(QStringLiteral("memorySpinValue"))->property("value").toDouble(), 2.0);
    QCOMPARE(obj(QStringLiteral("memorySpin"))->property("value").toInt(), 2048);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("memoryUnitCombo")), "activated",
                                      Q_ARG(int, 0)));
    QTRY_COMPARE(obj(QStringLiteral("memorySpin"))->property("unit").toString(),
                 QStringLiteral("MB"));

    // 表单硬规则：FieldRow 标签列 100px。
    const QList<QObject *> rows = childrenByPrefix(QStringLiteral("fieldRow"));
    QVERIFY(!rows.isEmpty());
    for (QObject *row : rows)
        QCOMPARE(row->property("labelWidth").toInt(), 100);

    // 顶部黄色冷修改提醒条已移除（改为子页副标题 + 底部帮助承担）：
    // 窗口顶部不再出现占满整行的 Banner，运行中也不再显示该提示条。
    QObject *coldBanner = obj(QStringLiteral("coldModifyBanner"));
    QVERIFY2(coldBanner == nullptr, "top cold-modify banner should be removed");
    m_libvirt->domainDetailReady(QStringLiteral("ubuntu"),
                                 makeQmlDetail(QStringLiteral("ubuntu"),
                                               vmstate::PowerState::Shutoff));
    QTRY_VERIFY(m_configCtl->isShutoff());

    // 切到处理器：SpinBox 对象与绑定。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configNav_cpu")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("vcpuSpin")) != nullptr);
    QCOMPARE(obj(QStringLiteral("vcpuSpin"))->property("value").toInt(), 2);

    // 依次访问硬件其余子页：每个子页都有独立 ScrollView。
    struct SectionCheck { const char *key; const char *scroll; const char *probe; };
    const QVector<SectionCheck> hardwareChecks{
        {"disk", "diskSectionScroll", "diskList"},
        {"network", "networkSectionScroll", "addNicButton"},
        {"network", "networkSectionScroll", "nicList"},
        {"display", "displaySectionScroll", "videoModelCombo"},
        {"boot", "bootSectionScroll", "bootOrderList"},
        {"cdrom", "cdromSectionScroll", "cdromCard"},
    };
    for (const SectionCheck &check : hardwareChecks) {
        QObject *nav = obj(QStringLiteral("configNav_") + QString::fromLatin1(check.key));
        QVERIFY(nav != nullptr);
        QVERIFY(QMetaObject::invokeMethod(nav, "clicked"));
        QTRY_VERIFY2(obj(QString::fromLatin1(check.scroll)) != nullptr
                     && obj(QString::fromLatin1(check.scroll))->property("visible").toBool(),
                     check.scroll);
        QVERIFY2(obj(QString::fromLatin1(check.probe)) != nullptr, check.probe);
    }
    // 网络适配器页（以网卡为中心）：网卡列表置顶 + 首屏主按钮「添加网卡」+ 上网方式说明三卡。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configNav_network")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("networkSectionScroll")) != nullptr
                && obj(QStringLiteral("networkSectionScroll"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("addNicButton")) != nullptr);
    QVERIFY(obj(QStringLiteral("addNicButton"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("nicList")) != nullptr);
    QVERIFY(obj(QStringLiteral("nicEmptyText")) != nullptr);
    QVERIFY(obj(QStringLiteral("nicRuleHint")) != nullptr);
    QVERIFY(obj(QStringLiteral("networkLegendRow")) != nullptr);
    // 上网方式说明三卡（NAT / 仅主机 / 桥接）为纯科普，不承载操作。
    QVERIFY(obj(QStringLiteral("networkModeCardNat")) != nullptr);
    QVERIFY(obj(QStringLiteral("networkModeCardHostOnly")) != nullptr);
    QVERIFY(obj(QStringLiteral("networkModeCardBridge")) != nullptr);
    // 网卡数量标签与操作反馈对象存在。
    QVERIFY(obj(QStringLiteral("nicCountLabel")) != nullptr);
    QVERIFY(obj(QStringLiteral("networkStatus")) != nullptr);

    // 布局回归：网卡卡片 / 说明卡必须由内容撑开自身高度（曾因父 Rectangle 未设 implicitHeight
    // 导致整页高度为 0、各区块纵向重叠）。区块按布局顺序排列且互不重叠。
    {
        QQuickItem *nicListItem = qobject_cast<QQuickItem *>(obj(QStringLiteral("nicList")));
        QQuickItem *nicCardItem = qobject_cast<QQuickItem *>(
            obj(QStringLiteral("nicCard_52:54:00:aa:bb:cc")));
        QQuickItem *ruleItem = qobject_cast<QQuickItem *>(obj(QStringLiteral("nicRuleHint")));
        QQuickItem *legendRowItem = qobject_cast<QQuickItem *>(
            obj(QStringLiteral("networkLegendRow")));
        QQuickItem *legendNatItem = qobject_cast<QQuickItem *>(
            obj(QStringLiteral("networkModeCardNat")));
        QVERIFY2(nicListItem != nullptr && nicCardItem != nullptr && ruleItem != nullptr
                     && legendRowItem != nullptr && legendNatItem != nullptr,
                 "network layout objects should exist");
        QTRY_VERIFY2(nicCardItem->height() > 80,
                     qPrintable(QStringLiteral("nic card height=%1").arg(nicCardItem->height())));
        QVERIFY2(legendNatItem->height() > 60,
                 qPrintable(QStringLiteral("legend card height=%1").arg(legendNatItem->height())));
        QTRY_VERIFY2(nicListItem->height() >= nicCardItem->height(),
                     qPrintable(QStringLiteral("nicList height=%1 card=%2")
                                    .arg(nicListItem->height()).arg(nicCardItem->height())));
        // 说明卡底部「适合」标签条须横向撑满，否则文字会溢出卡片。
        QQuickItem *legendNatInner = qobject_cast<QQuickItem *>(legendNatItem);
        QVERIFY(legendNatInner != nullptr);
        QVERIFY2(legendNatInner->width() > 150 && legendNatInner->height() > 80,
                 qPrintable(QStringLiteral("legend card w=%1 h=%2")
                                .arg(legendNatInner->width()).arg(legendNatInner->height())));
        // 纵向不重叠：网卡区 → 规则提示 → 上网方式说明。
        QVERIFY2(ruleItem->y() >= nicListItem->y() + nicListItem->height() - 0.5,
                 qPrintable(QStringLiteral("rule y=%1 nicList bottom=%2")
                                .arg(ruleItem->y()).arg(nicListItem->y() + nicListItem->height())));
        QVERIFY2(legendRowItem->y() >= ruleItem->y() + ruleItem->height() - 0.5,
                 qPrintable(QStringLiteral("legend y=%1 rule bottom=%2")
                                .arg(legendRowItem->y()).arg(ruleItem->y() + ruleItem->height())));
    }

    // 显卡说明：选中项说明与折叠对比帮助均可见，候选列表含 vmvga。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configNav_display")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("displaySectionScroll"))->property("visible").toBool());
    QObject *videoCombo = obj(QStringLiteral("videoModelCombo"));
    QVERIFY(videoCombo != nullptr);
    const QVariantList videoOptions = videoCombo->property("model").toList();
    QCOMPARE(videoOptions.size(), 4);
    bool hasVmvga = false;
    for (const QVariant &v : videoOptions) {
        if (v.toMap().value(QStringLiteral("value")).toString() == QLatin1String("vmvga"))
            hasVmvga = true;
    }
    QVERIFY(hasVmvga);
    QObject *videoCompare = obj(QStringLiteral("displayVideoCompare"));
    QVERIFY(videoCompare != nullptr);
    QCOMPARE(videoCompare->property("options").toList().size(), 4);

    // 整行可点击切换显卡：点击行左侧名称区域（而非仅右侧说明文字）。
    QObject *vmvgaRow = obj(QStringLiteral("videoModelRow_vmvga"));
    QVERIFY(vmvgaRow != nullptr);
    QQuickItem *vmvgaItem = qobject_cast<QQuickItem *>(vmvgaRow);
    QVERIFY(vmvgaItem != nullptr);
    QQuickWindow *dlgWin = vmvgaItem->window();
    QVERIFY(dlgWin != nullptr);
    // 显卡对比列表位于 ScrollView 内：小窗口/高字号下目标行可能在视口之外，先滚动到可见区域再点击。
    QObject *displayScroll = obj(QStringLiteral("displaySectionScroll"));
    QVERIFY(displayScroll != nullptr);
    auto *displayScrollItem = qobject_cast<QQuickItem *>(displayScroll);
    QVERIFY(displayScrollItem != nullptr);
    QObject *flickObj = displayScrollItem->property("contentItem").value<QObject *>();
    QVERIFY(flickObj != nullptr);
    QQuickItem *flickItem = qobject_cast<QQuickItem *>(flickObj);
    QVERIFY(flickItem != nullptr);
    {
        const qreal viewportH = displayScrollItem->height();
        const qreal rowTop = vmvgaItem->mapToItem(flickItem, QPointF(0, 0)).y();
        const qreal rowCenter = rowTop + vmvgaItem->height() / 2.0;
        const qreal contentH = flickItem->property("contentHeight").toReal();
        const qreal maxY = qMax<qreal>(0.0, contentH - viewportH);
        const qreal targetY = qBound<qreal>(0.0, rowCenter - viewportH / 2.0, maxY);
        flickItem->setProperty("contentY", targetY);
        QTRY_VERIFY(qAbs(flickItem->property("contentY").toReal() - targetY) < 1.0);
    }
    const QPointF leftSide = vmvgaItem->mapToScene(QPointF(14, vmvgaItem->height() / 2.0));
    QVERIFY2(leftSide.y() > 0 && leftSide.y() < dlgWin->height(),
             qPrintable(QStringLiteral("vmvga row scene y=%1 outside dialog height %2")
                        .arg(leftSide.y()).arg(dlgWin->height())));
    QTest::mouseClick(dlgWin, Qt::LeftButton, Qt::NoModifier, leftSide.toPoint());
    QTRY_COMPARE(videoCompare->property("selectedValue").toString(), QStringLiteral("vmvga"));

    // 硬盘容量输入：单位下拉紧随输入框，GB/TB/MB 切换只改变显示值。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configNav_disk")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("diskSectionRoot")) != nullptr
                && obj(QStringLiteral("diskSectionRoot"))->property("mode").toString()
                       == QStringLiteral("disk"));
    QTest::qWait(30);
    QTRY_VERIFY(obj(QStringLiteral("diskAddSize")) != nullptr);
    QObject *diskSize = obj(QStringLiteral("diskAddSize"));
    QObject *diskUnit = obj(QStringLiteral("diskAddUnitCombo"));
    QVERIFY(diskUnit != nullptr);
    QCOMPARE(diskSize->property("value").toDouble(), 20.0);
    QVERIFY(QMetaObject::invokeMethod(diskUnit, "activated", Q_ARG(int, 2)));   // TB
    QTRY_COMPARE(diskSize->property("unit").toString(), QStringLiteral("TB"));
    QTRY_VERIFY(qAbs(obj(QStringLiteral("diskAddSizeValue"))->property("value").toDouble()
                     - 20.0 / 1024.0) < 1e-6);
    QCOMPARE(diskSize->property("value").toDouble(), 20.0);
    QVERIFY(QMetaObject::invokeMethod(diskUnit, "activated", Q_ARG(int, 0)));   // MB
    QTRY_COMPARE(diskSize->property("unit").toString(), QStringLiteral("MB"));
    QTRY_COMPARE(obj(QStringLiteral("diskAddSizeValue"))->property("value").toInt(), 20480);
    QVERIFY(QMetaObject::invokeMethod(diskUnit, "activated", Q_ARG(int, 1)));   // GB
    QTRY_COMPARE(obj(QStringLiteral("diskAddSizeValue"))->property("value").toInt(), 20);

    // CD/DVD 重设计：当前光驱卡 + 双来源（应用内 ISO 镜像库 / deepin 系统文件管理器）+「准备挂载」确认。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configNav_cdrom")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("cdromSectionScroll")) != nullptr
                && obj(QStringLiteral("cdromSectionScroll"))->property("visible").toBool());
    QTRY_VERIFY(obj(QStringLiteral("cdromCard")) != nullptr);
    QCOMPARE(obj(QStringLiteral("cdromPageTitle"))->property("text").toString(), QStringLiteral("CD/DVD"));
    // 旧的自绘本地文件弹窗/公共 MediaPicker 不再挂在 CD/DVD 页上。
    QVERIFY2(obj(QStringLiteral("isoBrowseLoader")) == nullptr, "old QML FileDialog loader must be gone");
    QVERIFY2(obj(QStringLiteral("diskMediaPicker")) == nullptr, "old MediaPickerPopup must not be used by CD/DVD page");
    QVERIFY(obj(QStringLiteral("browseIsoButton")) != nullptr);
    QVERIFY(obj(QStringLiteral("pickFromLibraryButton")) != nullptr);
    QVERIFY(obj(QStringLiteral("pendingPlaceholder")) != nullptr
            && obj(QStringLiteral("pendingPlaceholder"))->property("visible").toBool());
    QVERIFY(!obj(QStringLiteral("pendingMountPanel"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("cdromCard"))->property("implicitHeight").toReal() > 80);

    // 页脚按页切换：CD/DVD 页只留帮助 + 即时生效说明 + 单个「关闭」，不出现误导性的取消/保存。
    QVERIFY(obj(QStringLiteral("configClosePage")) != nullptr
            && obj(QStringLiteral("configClosePage"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("configCdromFooterNote")) != nullptr
            && obj(QStringLiteral("configCdromFooterNote"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("configOk")) != nullptr && !obj(QStringLiteral("configOk"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("configCancel")) != nullptr && !obj(QStringLiteral("configCancel"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("configDiscard")) != nullptr && !obj(QStringLiteral("configDiscard"))->property("visible").toBool());
    QVERIFY(!obj(QStringLiteral("configPreviewText"))->property("visible").toBool());

    // 初始未挂载（fixture 无 cdrom 设备）：空态卡片 + 左侧摘要「光驱为空」。
    QCOMPARE(obj(QStringLiteral("cdromStatusText"))->property("text").toString(), QStringLiteral("光驱为空"));
    QCOMPARE(obj(QStringLiteral("cdromEmptyTitle"))->property("text").toString(), QStringLiteral("光驱里还没有光盘"));
    QCOMPARE(obj(QStringLiteral("configNav_cdrom"))->property("subtitle").toString(), QStringLiteral("光驱为空"));
    QVERIFY(!obj(QStringLiteral("ejectMediaButton"))->property("visible").toBool());

    // 注入已挂载光驱（ubuntu-qml.iso）：镜像名、路径、大小摘要、弹出按钮与左侧「已挂载」。
    libvirtdata::DomainDetail cdromMountedDetail =
        makeQmlDetail(QStringLiteral("ubuntu"), vmstate::PowerState::Running);
    libvirtdata::DiskInfo cdromDisk;
    cdromDisk.target = QStringLiteral("sda");
    cdromDisk.bus = QStringLiteral("sata");
    cdromDisk.device = QStringLiteral("cdrom");
    cdromDisk.format = QStringLiteral("raw");
    cdromDisk.path = m_isoLinuxPath;
    cdromMountedDetail.disks << cdromDisk;
    m_libvirt->domainDetailReady(QStringLiteral("ubuntu"), cdromMountedDetail);
    QTRY_COMPARE(obj(QStringLiteral("cdromStatusText"))->property("text").toString(), QStringLiteral("已挂载"));
    QTRY_COMPARE(obj(QStringLiteral("cdromMountedName"))->property("text").toString(), QStringLiteral("ubuntu-qml.iso"));
    QVERIFY(obj(QStringLiteral("cdromMountedPath"))->property("text").toString().contains(QStringLiteral("ubuntu-qml.iso")));
    QVERIFY(obj(QStringLiteral("cdromMountedMeta"))->property("text").toString().contains(QStringLiteral("MiB")));
    QCOMPARE(obj(QStringLiteral("configNav_cdrom"))->property("subtitle").toString(), QStringLiteral("已挂载"));
    QVERIFY(obj(QStringLiteral("ejectMediaButton"))->property("visible").toBool());
    QVERIFY(!obj(QStringLiteral("cdromEmptyTitle"))->property("visible").toBool());

    // ISO 镜像库弹层：搜索、无结果空态、当前已挂载禁选、确认后进入「准备挂载」。
    m_isoCtl->refresh();
    QTRY_VERIFY(m_isoCtl->entries().size() >= 2);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("pickFromLibraryButton")), "clicked"));
    QObject *libDlg = obj(QStringLiteral("cdromLibraryDialog"));
    QVERIFY(libDlg != nullptr);
    QTRY_VERIFY(libDlg->property("visible").toBool());
    QTRY_COMPARE(obj(QStringLiteral("cdromLibraryTitle"))->property("text").toString(), QStringLiteral("ISO 镜像库"));
    // 弹层打开时窗口级 Esc 关闭被抑制（Esc 先交给 Popup/搜索框处理，不会直接关掉设置窗口）；
    // 关闭弹层后抑制解除，再打开继续验证。
    QTRY_VERIFY(configDialogHost->property("suppressEscapeClose").toBool());
    QVERIFY(QMetaObject::invokeMethod(libDlg, "close"));
    QTRY_VERIFY(!libDlg->property("visible").toBool());
    QTRY_VERIFY(!configDialogHost->property("suppressEscapeClose").toBool());
    QVERIFY(configDialogHost->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("pickFromLibraryButton")), "clicked"));
    QTRY_VERIFY(libDlg->property("visible").toBool());
    QTRY_VERIFY(configDialogHost->property("suppressEscapeClose").toBool());
    QTRY_VERIFY(obj(QStringLiteral("cdromLibraryRow_0")) != nullptr
                && obj(QStringLiteral("cdromLibraryRow_1")) != nullptr);
    QObject *libRow0 = obj(QStringLiteral("cdromLibraryRow_0"));
    QObject *libRow1 = obj(QStringLiteral("cdromLibraryRow_1"));
    // 当前挂载项禁用（按名称排序后 ubuntu-qml.iso 在 row0），另一项默认选中，确认可用。
    QVERIFY(!libRow0->property("enabled").toBool() || !libRow1->property("enabled").toBool());
    QVERIFY(obj(QStringLiteral("cdromLibraryConfirm"))->property("enabled").toBool());
    obj(QStringLiteral("cdromLibrarySearch"))->setProperty("text", QStringLiteral("zzz-no-match"));
    QTRY_VERIFY(obj(QStringLiteral("cdromLibraryEmptyTitle")) != nullptr
                && obj(QStringLiteral("cdromLibraryEmptyTitle"))->property("visible").toBool());
    QCOMPARE(obj(QStringLiteral("cdromLibraryEmptyTitle"))->property("text").toString(),
             QStringLiteral("没有匹配的镜像"));
    QVERIFY(!obj(QStringLiteral("cdromLibraryConfirm"))->property("enabled").toBool());
    QVERIFY(obj(QStringLiteral("cdromLibrarySearchClear")) != nullptr
            && obj(QStringLiteral("cdromLibrarySearchClear"))->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("cdromLibrarySearchClear")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("cdromLibraryConfirm"))->property("enabled").toBool());
    QObject *libSelectRow = libRow0->property("enabled").toBool() ? libRow0 : libRow1;
    QVERIFY(QMetaObject::invokeMethod(libSelectRow, "clicked"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("cdromLibraryConfirm")), "clicked"));
    QTRY_VERIFY(!libDlg->property("visible").toBool());
    QTRY_VERIFY(obj(QStringLiteral("pendingMountPanel"))->property("visible").toBool());
    QCOMPARE(obj(QStringLiteral("pendingIsoName"))->property("text").toString(), QStringLiteral("Win11_Qml.iso"));
    QVERIFY(obj(QStringLiteral("pendingSourceText"))->property("text").toString().contains(QStringLiteral("ISO 镜像库")));
    QVERIFY(obj(QStringLiteral("pendingIsoMeta"))->property("text").toString().contains(QStringLiteral("MiB")));
    QTRY_COMPARE(obj(QStringLiteral("configNav_cdrom"))->property("subtitle").toString(), QStringLiteral("待挂载"));
    QVERIFY(obj(QStringLiteral("insertMediaButton")) != nullptr
            && obj(QStringLiteral("insertMediaButton"))->property("enabled").toBool());
    QVERIFY(!obj(QStringLiteral("pendingPlaceholder"))->property("visible").toBool());

    // 确认挂载：下发 changeMedia（尚不自动挂载，必须先进入待挂载条再点按钮）。
    QSignalSpy mediaSpy(m_configCtl, &ConfigController::actionDispatched);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("insertMediaButton")), "clicked"));
    QTRY_VERIFY(mediaSpy.count() >= 1);
    QCOMPARE(mediaSpy.last().at(0).toString(), QStringLiteral("changeMedia"));
    QCOMPARE(mediaSpy.last().at(1).toMap().value(QStringLiteral("path")).toString(), m_isoWinPath);
    QVERIFY(!obj(QStringLiteral("insertMediaButton"))->property("enabled").toBool());
    QVERIFY(obj(QStringLiteral("pendingStateText"))->property("text").toString().contains(QStringLiteral("正在挂载")));
    m_configCtl->onOperationFinished(true, QStringLiteral("已更换安装介质"));
    QTRY_VERIFY(!obj(QStringLiteral("pendingMountPanel"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("pendingPlaceholder"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("configToast"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("configToast"))->property("message").toString().contains(QStringLiteral("已挂载")));
    libvirtdata::DomainDetail win11Detail = cdromMountedDetail;
    win11Detail.disks.last().path = m_isoWinPath;
    m_libvirt->domainDetailReady(QStringLiteral("ubuntu"), win11Detail);
    QTRY_COMPARE(obj(QStringLiteral("cdromMountedName"))->property("text").toString(), QStringLiteral("Win11_Qml.iso"));
    QTRY_COMPARE(obj(QStringLiteral("configNav_cdrom"))->property("subtitle").toString(), QStringLiteral("已挂载"));

    // 弹出光驱：即时下发 ejectMedia；详情清空后回到空态。
    mediaSpy.clear();
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("ejectMediaButton")), "clicked"));
    QTRY_COMPARE(mediaSpy.count(), 1);
    QCOMPARE(mediaSpy.at(0).at(0).toString(), QStringLiteral("ejectMedia"));
    QVERIFY(!obj(QStringLiteral("ejectMediaButton"))->property("enabled").toBool());
    m_configCtl->onOperationFinished(true, QStringLiteral("已弹出光驱"));
    libvirtdata::DomainDetail emptyCdromDetail = win11Detail;
    emptyCdromDetail.disks.last().path.clear();
    m_libvirt->domainDetailReady(QStringLiteral("ubuntu"), emptyCdromDetail);
    QTRY_COMPARE(obj(QStringLiteral("cdromStatusText"))->property("text").toString(), QStringLiteral("光驱为空"));
    QTRY_COMPARE(obj(QStringLiteral("configNav_cdrom"))->property("subtitle").toString(), QStringLiteral("光驱为空"));
    QVERIFY(obj(QStringLiteral("configToast"))->property("message").toString().contains(QStringLiteral("已弹出光驱")));

    // 浏览本地文件：调用 deepin 系统文件管理器（D-Bus）；服务缺失时页内明确报错，不打开自绘弹层。
    m_configCtl->setFileDialogServiceForTest(QStringLiteral("com.deepin.filemanager.filedialog.kvmtest.missing"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("browseIsoButton")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("cdromSourceError")) != nullptr
                && obj(QStringLiteral("cdromSourceError"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("cdromSourceError"))->property("text").toString()
            .contains(QStringLiteral("deepin 文件管理器")));
    // 失败后必须解除 fileDialogBusy（两个来源入口重新可用），否则页签会卡在禁用态。
    QTRY_VERIFY(obj(QStringLiteral("browseIsoButton"))->property("enabled").toBool()
                && obj(QStringLiteral("pickFromLibraryButton"))->property("enabled").toBool());
    m_configCtl->setFileDialogServiceForTest(QString());

    // 系统文件管理器选中 ISO 后：仅回填「准备挂载」条（不自动挂载），并记住上次目录。
    m_configCtl->isoFileDialogSelected(m_isoLinuxPath);
    QTRY_VERIFY(obj(QStringLiteral("pendingMountPanel"))->property("visible").toBool());
    QCOMPARE(obj(QStringLiteral("pendingIsoName"))->property("text").toString(), QStringLiteral("ubuntu-qml.iso"));
    QVERIFY(obj(QStringLiteral("pendingSourceText"))->property("text").toString().contains(QStringLiteral("本地文件")));
    QVERIFY(obj(QStringLiteral("pendingIsoMeta"))->property("text").toString().contains(QStringLiteral("MiB")));
    QVERIFY(!obj(QStringLiteral("cdromSourceError"))->property("visible").toBool());
    QTRY_COMPARE(m_config->isoDirectory(), m_isoDir.path());
    QVERIFY(obj(QStringLiteral("insertMediaButton"))->property("enabled").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("cancelPendingButton")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("pendingPlaceholder"))->property("visible").toBool());

    // 手动输入 ISO 路径：默认折叠；空值 / 非 .iso / 不存在分别就地报错；合法路径进入待挂载。
    QVERIFY(!obj(QStringLiteral("manualPathBody"))->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("manualPathToggle")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("manualPathBody"))->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("manualPathUseButton")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("manualPathError")) != nullptr
                && obj(QStringLiteral("manualPathError"))->property("visible").toBool());
    QCOMPARE(obj(QStringLiteral("manualPathError"))->property("text").toString(), QStringLiteral("请输入 ISO 文件路径"));
    obj(QStringLiteral("manualIsoPathField"))->setProperty("text", QStringLiteral("/home/Nano/not-iso.img"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("manualPathUseButton")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("manualPathError"))->property("text").toString().contains(QStringLiteral(".iso")));
    obj(QStringLiteral("manualIsoPathField"))->setProperty("text", m_isoDir.filePath(QStringLiteral("missing.iso")));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("manualPathUseButton")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("manualPathError"))->property("text").toString().contains(QStringLiteral("找不到")));
    obj(QStringLiteral("manualIsoPathField"))->setProperty("text", m_isoWinPath);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("manualPathUseButton")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("pendingMountPanel"))->property("visible").toBool());
    QCOMPARE(obj(QStringLiteral("pendingIsoName"))->property("text").toString(), QStringLiteral("Win11_Qml.iso"));
    QVERIFY(obj(QStringLiteral("pendingSourceText"))->property("text").toString().contains(QStringLiteral("手动输入")));
    QVERIFY(!obj(QStringLiteral("manualPathBody"))->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("cancelPendingButton")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("pendingPlaceholder"))->property("visible").toBool());

    // 切到选项页签：页脚恢复常规的取消/保存与预览；CD/DVD 专属「关闭」隐藏。
    QVERIFY(QMetaObject::invokeMethod(tabOptions, "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("configOk"))->property("visible").toBool());
    QVERIFY(!obj(QStringLiteral("configClosePage"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("configPreviewText"))->property("visible").toBool());
    // 左侧 6 项 + 每个子页独立 ScrollView。
    const QStringList optionKeys{QStringLiteral("general"), QStringLiteral("power"),
                                 QStringLiteral("snapshot"), QStringLiteral("share"),
                                 QStringLiteral("tools"), QStringLiteral("advanced")};
    for (const QString &key : optionKeys) {
        QVERIFY2(obj(QStringLiteral("configNav_") + key) != nullptr,
                 qPrintable(QStringLiteral("missing option nav ") + key));
    }
    QTRY_VERIFY(obj(QStringLiteral("generalSectionScroll")) != nullptr
                && obj(QStringLiteral("generalSectionScroll"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("generalNoteField")) != nullptr);
    QVERIFY(obj(QStringLiteral("cloneButton")) != nullptr);
    QVERIFY(obj(QStringLiteral("exportButton")) != nullptr);

    const QVector<SectionCheck> optionChecks{
        {"power", "powerSectionScroll", "autostartSwitch"},
        {"snapshot", "snapshotSectionScroll", "snapshotRecentList"},
        {"snapshot", "snapshotSectionScroll", "openSnapshotManager"},
        {"share", "shareSectionScroll", "spiceShareField"},
        {"tools", "toolsSectionScroll", "toolsStatusBadge"},
        {"advanced", "advancedSectionScroll", "sendCadButton"},
    };
    for (const SectionCheck &check : optionChecks) {
        QObject *nav = obj(QStringLiteral("configNav_") + QString::fromLatin1(check.key));
        QVERIFY(nav != nullptr);
        QVERIFY(QMetaObject::invokeMethod(nav, "clicked"));
        QTRY_VERIFY2(obj(QString::fromLatin1(check.scroll)) != nullptr
                     && obj(QString::fromLatin1(check.scroll))->property("visible").toBool(),
                     check.scroll);
        QVERIFY2(obj(QString::fromLatin1(check.probe)) != nullptr, check.probe);
    }
    // 选项页也有 100px 标签列的 FieldRow。
    const QList<QObject *> optionRows = childrenByPrefix(QStringLiteral("fieldRow"));
    QVERIFY(!optionRows.isEmpty());
    for (QObject *row : optionRows)
        QCOMPARE(row->property("labelWidth").toInt(), 100);

    // 运行中：顶部提醒条仍不出现（已移除），底部有预览/保存/取消。
    m_libvirt->domainDetailReady(QStringLiteral("ubuntu"),
                                 makeQmlDetail(QStringLiteral("ubuntu"),
                                               vmstate::PowerState::Running));
    QTRY_VERIFY(!m_configCtl->isShutoff());
    QVERIFY2(obj(QStringLiteral("coldModifyBanner")) == nullptr,
             "top cold-modify banner should stay removed");
    QObject *preview = obj(QStringLiteral("configPreviewText"));
    QObject *okButton = obj(QStringLiteral("configOk"));
    QObject *cancelButton = obj(QStringLiteral("configCancel"));
    QVERIFY(preview != nullptr && okButton != nullptr && cancelButton != nullptr);
    QTRY_COMPARE(preview->property("text").toString(), QStringLiteral("无未应用修改"));
    QTRY_VERIFY(!okButton->property("enabled").toBool());

    // 未保存修改：预览变化、保存按钮可用。
    m_configCtl->setPendingVcpu(4);
    QTRY_VERIFY(preview->property("text").toString().contains(QStringLiteral("CPU 核心数：2 → 4")));
    QTRY_VERIFY(okButton->property("enabled").toBool());
    QCOMPARE(okButton->property("text").toString(), QStringLiteral("保存并重启"));

    // 取消触发未保存确认；取消确认不关闭、不丢修改；确认放弃才关闭并回滚。
    QVERIFY(QMetaObject::invokeMethod(cancelButton, "clicked"));
    QObject *discardMask = obj(QStringLiteral("configDiscardConfirm"));
    QVERIFY(discardMask != nullptr);
    QTRY_VERIFY(discardMask->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("configDiscardConfirmMessage"))->property("text").toString()
                .contains(QStringLiteral("未保存")));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configDiscardConfirmCancel")), "clicked"));
    QTRY_VERIFY(!discardMask->property("visible").toBool());
    QVERIFY(configDialogHost->property("visible").toBool());
    QVERIFY(m_configCtl->dirty());
    QVERIFY(QMetaObject::invokeMethod(cancelButton, "clicked"));
    QTRY_VERIFY(discardMask->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configDiscardConfirmOk")), "clicked"));
    QTRY_VERIFY(!configDialogHost->property("visible").toBool());
    QVERIFY(!m_configCtl->dirty());
    QCOMPARE(m_configCtl->pendingVcpu(), 2);

    // 再开：保存链路（硬件/选项页仍正常，点击保存下发并关闭）。
    QVERIFY(QMetaObject::invokeMethod(m_shell, "configRequested"));
    QTRY_VERIFY(configDialogHost->property("visible").toBool());
    m_libvirt->domainDetailReady(QStringLiteral("ubuntu"),
                                 makeQmlDetail(QStringLiteral("ubuntu"),
                                               vmstate::PowerState::Running));
    QTRY_VERIFY(m_configCtl->loaded());
    m_configCtl->setPendingVcpu(4);
    QTRY_VERIFY(obj(QStringLiteral("configOk"))->property("enabled").toBool());
    QSignalSpy applySpy(m_configCtl, &ConfigController::actionDispatched);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configOk")), "clicked"));
    QTRY_VERIFY(!configDialogHost->property("visible").toBool());
    QVERIFY(!m_configCtl->dirty());
    QCOMPARE(m_configCtl->pendingVcpu(), 4);
    QTRY_VERIFY(applySpy.count() >= 1);
    QCOMPARE(applySpy.at(0).at(0).toString(), QStringLiteral("applyComputeConfig"));
}

void TestQmlMatrix::test_snapshotManager()
{
    m_shell->selectDomain(QStringLiteral("ubuntu"));
    QVERIFY(QMetaObject::invokeMethod(m_shell, "snapshotRequested"));
    QObject *manager = obj(QStringLiteral("snapshotManagerHost"));
    QVERIFY(manager != nullptr);
    QTRY_VERIFY(manager->property("visible").toBool());
    QCOMPARE(m_snapshotCtl->domain(), QStringLiteral("ubuntu"));

    m_libvirt->domainDetailReady(QStringLiteral("ubuntu"),
                                 makeQmlDetail(QStringLiteral("ubuntu"),
                                               vmstate::PowerState::Running));
    m_libvirt->snapshotsReady(QStringLiteral("ubuntu"),
                              QVector<libvirtdata::SnapshotInfo>{
                                  makeQmlSnapshot(QStringLiteral("s1"), QString(), false, false),
                                  makeQmlSnapshot(QStringLiteral("s2"), QStringLiteral("s1"), true, true),
                                  makeQmlSnapshot(QStringLiteral("s3"), QString(), false, false)});
    QTRY_VERIFY(m_snapshotCtl->loaded());
    QTRY_COMPARE(m_snapshotCtl->count(), 3);

    // 树根「你在这里（当前状态）」+ 子节点缩进/展开（默认展开）。
    QObject *rootHere = obj(QStringLiteral("snapshotRootHere"));
    QVERIFY2(rootHere != nullptr, "snapshot tree must have root here node");
    QObject *s1Node = obj(QStringLiteral("snapshotNode_s1"));
    QObject *s2Node = obj(QStringLiteral("snapshotNode_s2"));
    QObject *s3Node = obj(QStringLiteral("snapshotNode_s3"));
    QVERIFY2(s1Node != nullptr && s2Node != nullptr && s3Node != nullptr,
             "snapshot nodes should be rendered");

    // 折叠/展开：toggle s1 隐藏子节点 s2，再展开恢复。
    QObject *tree = obj(QStringLiteral("snapshotTree"));
    QVERIFY(tree != nullptr);
    QVERIFY(QMetaObject::invokeMethod(tree, "toggle", Q_ARG(QVariant, QStringLiteral("s1"))));
    QTRY_VERIFY(obj(QStringLiteral("snapshotNode_s2")) == nullptr);
    QVERIFY(QMetaObject::invokeMethod(tree, "toggle", Q_ARG(QVariant, QStringLiteral("s1"))));
    QTRY_VERIFY(obj(QStringLiteral("snapshotNode_s2")) != nullptr);

    // 默认选中 current 快照 s2；详情同步（名称/时间/所属 VM/含内存徽标/说明）。
    QCOMPARE(m_snapshotCtl->selectedName(), QStringLiteral("s2"));
    QTRY_COMPARE(obj(QStringLiteral("snapshotDetailName"))->property("text").toString(),
                 QStringLiteral("s2"));
    QCOMPARE(obj(QStringLiteral("snapshotDetailTime"))->property("text").toString(),
             QStringLiteral("2026-12-17 10:00:00"));
    QCOMPARE(obj(QStringLiteral("snapshotDetailVm"))->property("text").toString(),
             QStringLiteral("ubuntu"));
    QVERIFY(obj(QStringLiteral("snapshotDetailMemoryBadge"))->property("text").toString()
                .contains(QStringLiteral("含内存")));
    QVERIFY(obj(QStringLiteral("snapshotDetailDesc"))->property("text").toString()
                .contains(QStringLiteral("desc-s2")));

    // 选择 s1：详情切换为仅磁盘状态 + 说明 desc-s1。
    m_snapshotCtl->select(QStringLiteral("s1"));
    QTRY_COMPARE(obj(QStringLiteral("snapshotDetailName"))->property("text").toString(),
                 QStringLiteral("s1"));
    QVERIFY(obj(QStringLiteral("snapshotDetailMemoryBadge"))->property("text").toString()
                .contains(QStringLiteral("仅磁盘")));

    QSignalSpy actionSpy(m_snapshotCtl, &SnapshotController::actionDispatched);

    // 转到：确认弹层（含回滚提示）；取消不执行；确认才下发。
    QObject *revertButton = obj(QStringLiteral("snapshotRevertButton"));
    QObject *revertConfirm = obj(QStringLiteral("snapshotRevertConfirm"));
    QVERIFY(revertButton != nullptr && revertConfirm != nullptr);
    QVERIFY(QMetaObject::invokeMethod(revertButton, "clicked"));
    QTRY_VERIFY(revertConfirm->property("visible").toBool());
    const QString revertText =
        obj(QStringLiteral("snapshotRevertConfirmMessage"))->property("text").toString();
    QVERIFY2(!revertText.isEmpty() && revertText.contains(QStringLiteral("回滚")),
             "revert confirm message should explain rollback");
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("snapshotRevertConfirmCancel")), "clicked"));
    QTRY_VERIFY(!revertConfirm->property("visible").toBool());
    QCOMPARE(actionSpy.count(), 0);

    QVERIFY(QMetaObject::invokeMethod(revertButton, "clicked"));
    QTRY_VERIFY(revertConfirm->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("snapshotRevertConfirmOk")), "clicked"));
    QTRY_COMPARE(actionSpy.count(), 1);
    QCOMPARE(actionSpy.at(0).at(0).toString(), QStringLiteral("revertSnapshot"));
    QCOMPARE(actionSpy.at(0).at(1).toMap().value(QStringLiteral("name")).toString(),
             QStringLiteral("s1"));

    // 删除：确认文案含子快照提示；取消不执行；确认才下发。
    QObject *deleteButton = obj(QStringLiteral("snapshotDeleteButton"));
    QObject *deleteConfirm = obj(QStringLiteral("snapshotDeleteConfirm"));
    QVERIFY(deleteButton != nullptr && deleteConfirm != nullptr);
    QVERIFY(QMetaObject::invokeMethod(deleteButton, "clicked"));
    QTRY_VERIFY(deleteConfirm->property("visible").toBool());
    const QString deleteText =
        obj(QStringLiteral("snapshotDeleteConfirmMessage"))->property("text").toString();
    QVERIFY(deleteText.contains(QStringLiteral("s1")));
    QVERIFY(deleteText.contains(QStringLiteral("1 个子快照")));
    QVERIFY(deleteText.contains(QStringLiteral("提升")));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("snapshotDeleteConfirmCancel")), "clicked"));
    QTRY_VERIFY(!deleteConfirm->property("visible").toBool());
    QCOMPARE(actionSpy.count(), 1);
    QVERIFY(QMetaObject::invokeMethod(deleteButton, "clicked"));
    QTRY_VERIFY(deleteConfirm->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("snapshotDeleteConfirmOk")), "clicked"));
    QTRY_COMPARE(actionSpy.count(), 2);
    QCOMPARE(actionSpy.at(1).at(0).toString(), QStringLiteral("deleteSnapshot"));
    QCOMPARE(actionSpy.at(1).at(1).toMap().value(QStringLiteral("name")).toString(),
             QStringLiteral("s1"));

    // 拍摄表单：重名拒绝留在面板并显示错误；合法名称下发并收起面板。
    QObject *createButton = obj(QStringLiteral("snapshotCreateButton"));
    QObject *createPane = obj(QStringLiteral("snapshotCreatePane"));
    QVERIFY(createButton != nullptr && createPane != nullptr);
    QVERIFY(!createPane->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(createButton, "clicked"));
    QTRY_VERIFY(createPane->property("visible").toBool());
    QObject *nameField = obj(QStringLiteral("snapshotCreateName"));
    QVERIFY(nameField != nullptr);
    QVERIFY(!nameField->property("text").toString().isEmpty());
    nameField->setProperty("text", QStringLiteral("s1"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("snapshotCreateConfirm")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("snapshotCreateError"))->property("text").toString()
                .contains(QStringLiteral("已存在")));
    QVERIFY(createPane->property("visible").toBool());
    QCOMPARE(actionSpy.count(), 2);

    nameField->setProperty("text", QStringLiteral("new-snap"));
    obj(QStringLiteral("snapshotCreateDescription"))->setProperty("text", QStringLiteral("note"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("snapshotCreateConfirm")), "clicked"));
    QTRY_VERIFY(!createPane->property("visible").toBool());
    QCOMPARE(actionSpy.count(), 3);
    QCOMPARE(actionSpy.at(2).at(0).toString(), QStringLiteral("createSnapshot"));
    const QVariantMap createArgs = actionSpy.at(2).at(1).toMap();
    QCOMPARE(createArgs.value(QStringLiteral("name")).toString(), QStringLiteral("new-snap"));
    QCOMPARE(createArgs.value(QStringLiteral("description")).toString(), QStringLiteral("note"));

    // 关闭按钮隐藏管理器。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("snapshotCloseButton")), "clicked"));
    QTRY_VERIFY(!manager->property("visible").toBool());
}


static libvirtdata::PoolDetail makeQmlPool(const QString &name, const QString &path, bool active,
                                           qint64 capacityGiB, qint64 availableGiB)
{
    libvirtdata::PoolDetail pool;
    pool.name = name;
    pool.path = path;
    pool.active = active;
    pool.autostart = true;
    pool.capacityGiB = capacityGiB;
    pool.availableGiB = availableGiB;
    return pool;
}

void TestQmlMatrix::test_snapshotClone()
{
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Shutoff, 2, 4096)});
    m_libvirt->domainDetailReady(QStringLiteral("ubuntu"),
                                 makeQmlDetail(QStringLiteral("ubuntu"), vmstate::PowerState::Shutoff));
    libvirtdata::PoolDetail pool;
    pool.name = QStringLiteral("default");
    pool.path = QStringLiteral("/var/lib/libvirt/images");
    pool.active = true;
    pool.availableGiB = 50;
    pool.capacityGiB = 100;
    m_libvirt->poolsReady({pool});
    QCoreApplication::processEvents();
    m_shell->selectDomain(QStringLiteral("ubuntu"));

    QVERIFY(QMetaObject::invokeMethod(m_shell, "snapshotRequested"));
    QObject *manager = obj(QStringLiteral("snapshotManagerHost"));
    QVERIFY(manager != nullptr);
    QTRY_VERIFY(manager->property("visible").toBool());
    QTRY_COMPARE(m_snapshotCtl->domain(), QStringLiteral("ubuntu"));

    // 克隆按钮启用；展开克隆表单并带默认名称。
    QObject *cloneBtn = obj(QStringLiteral("snapshotCloneButton"));
    QVERIFY(cloneBtn != nullptr);
    QVERIFY(cloneBtn->property("enabled").toBool());
    QObject *clonePane = obj(QStringLiteral("snapshotClonePane"));
    QVERIFY(clonePane != nullptr);
    QVERIFY(!clonePane->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(cloneBtn, "clicked"));
    QTRY_VERIFY(clonePane->property("visible").toBool());
    QTRY_VERIFY(obj(QStringLiteral("snapshotCloneName")) != nullptr);
    QCOMPARE(obj(QStringLiteral("snapshotCloneName"))->property("text").toString(),
             QStringLiteral("ubuntu-clone"));

    // 空名称拒绝并留在面板；合法名称 + 链接克隆下发 cloneDomain。
    QSignalSpy actionSpy(m_snapshotCtl, &SnapshotController::actionDispatched);
    obj(QStringLiteral("snapshotCloneName"))->setProperty("text", QStringLiteral("  "));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("snapshotCloneConfirm")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("snapshotCloneError"))->property("text").toString()
                .contains(QStringLiteral("名称")));
    QCOMPARE(actionSpy.count(), 0);

    obj(QStringLiteral("snapshotCloneName"))->setProperty("text", QStringLiteral("ubuntu-clone"));
    obj(QStringLiteral("snapshotCloneLinked"))->setProperty("checked", true);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("snapshotCloneConfirm")), "clicked"));
    QTRY_COMPARE(actionSpy.count(), 1);
    QCOMPARE(actionSpy.at(0).at(0).toString(), QStringLiteral("cloneDomain"));
    const QVariantMap args = actionSpy.at(0).at(1).toMap();
    QCOMPARE(args.value(QStringLiteral("newName")).toString(), QStringLiteral("ubuntu-clone"));
    QCOMPARE(args.value(QStringLiteral("pool")).toString(), QStringLiteral("default"));
    QCOMPARE(args.value(QStringLiteral("linked")).toBool(), true);
    QTRY_VERIFY(!clonePane->property("visible").toBool());

    // 运行中拒绝克隆（控制器校验）。
    m_libvirt->domainDetailReady(QStringLiteral("ubuntu"),
                                 makeQmlDetail(QStringLiteral("ubuntu"), vmstate::PowerState::Running));
    QTRY_VERIFY(m_snapshotCtl->cloneDomain(QStringLiteral("x-clone"),
                                           QStringLiteral("default"), false)
                .contains(QStringLiteral("关机")));

    manager->setProperty("visible", false);
    QTRY_VERIFY(!manager->property("visible").toBool());
}

void TestQmlMatrix::test_storageToolPage()
{
    if (m_shell->currentTab() != QStringLiteral("home"))
        m_shell->activateTab(QStringLiteral("home"));
    QSignalSpy dispatchSpy(m_storageCtl, &StorageController::actionDispatched);

    // 入口：库底部「存储池」按钮 → 单例工具标签（Shell.openToolTab("storage")）。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("libToolStorage")), "clicked"));
    QTRY_COMPARE(m_shell->currentTab(), QStringLiteral("tool:storage"));
    QTRY_VERIFY(obj(QStringLiteral("storageView")) != nullptr);
    const int tabCount = m_shell->tabs().size();
    QVERIFY(tabCount >= 2);
    m_shell->openToolTab(QStringLiteral("storage"));
    QCOMPARE(m_shell->tabs().size(), tabCount); // 单例：不重复新增

    // 注入两个池：default 被引用（阻止删除），isos 未被引用。
    libvirtdata::PoolDetail def =
        makeQmlPool(QStringLiteral("default"), QStringLiteral("/var/lib/libvirt/images"), true,
                    200, 136);
    libvirtdata::PoolVolumeInfo vol1;
    vol1.name = QStringLiteral("ubuntu.qcow2");
    vol1.format = QStringLiteral("qcow2");
    vol1.capacityGiB = 40;
    vol1.allocationGiB = 20;
    vol1.path = QStringLiteral("/var/lib/libvirt/images/ubuntu.qcow2");
    vol1.usedBy = QStringList{QStringLiteral("ubuntu")};
    libvirtdata::PoolVolumeInfo vol2;
    vol2.name = QStringLiteral("win11.qcow2");
    vol2.format = QStringLiteral("qcow2");
    vol2.capacityGiB = 24;
    vol2.allocationGiB = 24;
    vol2.path = QStringLiteral("/var/lib/libvirt/images/win11.qcow2");
    def.volumes << vol1 << vol2;
    libvirtdata::PoolDetail isos =
        makeQmlPool(QStringLiteral("isos"), QStringLiteral("/var/lib/libvirt/iso"), true, 50, 25);
    isos.active = false;
    isos.autostart = false;
    m_libvirt->poolsReady({def, isos});
    QTRY_COMPARE(m_storageCtl->poolCount(), 2);

    // 头部：默认池徽标 + 新建/刷新按钮 + 搜索/排序 + 池列表行。
    QTRY_VERIFY(obj(QStringLiteral("storageDefaultBadge")) != nullptr);
    QVERIFY(obj(QStringLiteral("storageDefaultBadge"))->property("text").toString()
                .contains(QStringLiteral("default")));
    QVERIFY(obj(QStringLiteral("storageCreateButton")) != nullptr);
    QVERIFY(obj(QStringLiteral("storageRefreshButton")) != nullptr);
    QVERIFY(obj(QStringLiteral("poolSearch")) != nullptr);
    QVERIFY(obj(QStringLiteral("poolSort")) != nullptr);
    QTRY_VERIFY(obj(QStringLiteral("poolRow_default")) != nullptr
                && obj(QStringLiteral("poolRow_isos")) != nullptr);

    // 默认选中 default：详情 / 容量条 / 卷表 / 引用徽标。
    QCOMPARE(m_storageCtl->selectedName(), QStringLiteral("default"));
    QTRY_VERIFY(obj(QStringLiteral("poolDetailName")) != nullptr
                && obj(QStringLiteral("poolDetailName"))->property("text").toString()
                       .contains(QStringLiteral("default")));
    QTRY_VERIFY(obj(QStringLiteral("poolUsageText")) != nullptr);
    QVERIFY(obj(QStringLiteral("poolUsageText"))->property("text").toString()
                .contains(QStringLiteral("64 GiB")));
    QVERIFY(obj(QStringLiteral("poolUsageText"))->property("text").toString()
                .contains(QStringLiteral("200 GiB")));
    QVERIFY(obj(QStringLiteral("poolUsageText"))->property("text").toString()
                .contains(QStringLiteral("32%")));
    QTRY_VERIFY(obj(QStringLiteral("poolUsageBar")) != nullptr
                && obj(QStringLiteral("poolUsageBar"))->property("width").toDouble() > 0);
    QTRY_VERIFY(obj(QStringLiteral("poolVolumeRow_ubuntu.qcow2")) != nullptr);
    QVERIFY(obj(QStringLiteral("poolVolumeRow_win11.qcow2")) != nullptr);
    QCOMPARE(obj(QStringLiteral("poolVolumeUsedBy_ubuntu.qcow2"))->property("text").toString(),
             QStringLiteral("ubuntu"));
    QCOMPARE(obj(QStringLiteral("poolVolumeUsedBy_win11.qcow2"))->property("text").toString(),
             QStringLiteral("未引用"));
    QVERIFY(obj(QStringLiteral("poolDefaultMark")) != nullptr
            && obj(QStringLiteral("poolDefaultMark"))->property("visible").toBool());
    QVERIFY(!obj(QStringLiteral("poolSetDefaultButton"))->property("enabled").toBool());
    QVERIFY(obj(QStringLiteral("poolEnsureReadyButton")) != nullptr);
    QVERIFY(!obj(QStringLiteral("poolEnsureReadyButton"))->property("enabled").toBool());

    // 新建目录池遮罩：浏览按钮统一走 ConfigCtl.browseDirectory（deepin dde-file-dialog 目录模式，
    // 离屏测试不发起 D-Bus 调用），保留手动输入。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("storageCreateButton")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("newPoolOverlay")) != nullptr
                && obj(QStringLiteral("newPoolOverlay"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("newPoolBrowse")) != nullptr);
    QVERIFY(obj(QStringLiteral("newPoolPathError")) != nullptr);

    // 校验：空名称、相对路径、重复目录均就地提示且不关闭弹窗。
    obj(QStringLiteral("newPoolName"))->setProperty("text", QString());
    obj(QStringLiteral("newPoolPath"))->setProperty("text", QStringLiteral("/srv/data"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("newPoolOk")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("newPoolError"))->property("text").toString()
                .contains(QStringLiteral("不能为空")));
    QVERIFY(obj(QStringLiteral("newPoolOverlay"))->property("visible").toBool());
    obj(QStringLiteral("newPoolName"))->setProperty("text", QStringLiteral("data"));
    obj(QStringLiteral("newPoolPath"))->setProperty("text", QStringLiteral("relative/path"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("newPoolOk")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("newPoolPathError"))->property("text").toString()
                .contains(QStringLiteral("绝对路径")));
    obj(QStringLiteral("newPoolPath"))->setProperty("text", QStringLiteral("/var/lib/libvirt/images"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("newPoolOk")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("newPoolPathError"))->property("text").toString()
                .contains(QStringLiteral("已有存储池使用该目录")));
    QVERIFY(obj(QStringLiteral("newPoolOverlay"))->property("visible").toBool());
    obj(QStringLiteral("newPoolPath"))->setProperty("text", QStringLiteral("/srv/data"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("newPoolOk")), "clicked"));
    QTRY_VERIFY(!obj(QStringLiteral("newPoolOverlay"))->property("visible").toBool());
    QCOMPARE(dispatchSpy.count(), 1);
    QCOMPARE(dispatchSpy.at(0).at(0).toString(), QStringLiteral("createPool"));
    QVERIFY(obj(QStringLiteral("storageStatus"))->property("text").toString()
                .contains(QStringLiteral("正在创建存储池")));

    // 删除被引用池：阻止（不开确认，状态给出原因）。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("poolDeleteButton")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("storageStatus"))->property("text").toString()
                .contains(QStringLiteral("仍被虚拟机引用")));
    QVERIFY(!obj(QStringLiteral("poolDeleteConfirmMask"))->property("visible").toBool());

    // 选中停用且未自启的 isos → 启动并设为自启 → 设为默认池 → 徽标/标记同步。
    m_storageCtl->select(QStringLiteral("isos"));
    QTRY_VERIFY(obj(QStringLiteral("poolDetailName"))->property("text").toString()
                .contains(QStringLiteral("isos")));
    QTRY_VERIFY(obj(QStringLiteral("poolEnsureReadyButton"))->property("enabled").toBool());
    QVERIFY(obj(QStringLiteral("poolEnsureReadyButton"))->property("text").toString()
                .contains(QStringLiteral("启动并设为自启")));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("poolEnsureReadyButton")), "clicked"));
    QCOMPARE(dispatchSpy.count(), 2);
    QCOMPARE(dispatchSpy.at(1).at(0).toString(), QStringLiteral("ensurePoolReady"));
    QVERIFY(obj(QStringLiteral("storageStatus"))->property("text").toString()
                .contains(QStringLiteral("正在启动存储池并设为开机自启")));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("poolSetDefaultButton")), "clicked"));
    QTRY_COMPARE(m_storageCtl->defaultPool(), QStringLiteral("isos"));
    QTRY_VERIFY(obj(QStringLiteral("storageDefaultBadge"))->property("text").toString()
                .contains(QStringLiteral("isos")));
    QTRY_VERIFY(obj(QStringLiteral("poolDefaultMark"))->property("visible").toBool());

    // 删除未引用池：确认弹层；取消不执行；确认才下发。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("poolDeleteButton")), "clicked"));
    QObject *deleteMask = obj(QStringLiteral("poolDeleteConfirmMask"));
    QVERIFY(deleteMask != nullptr);
    QTRY_VERIFY(deleteMask->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("poolDeleteConfirmMessage"))->property("text").toString()
                .contains(QStringLiteral("isos")));
    QVERIFY(obj(QStringLiteral("poolDeleteConfirmMessage"))->property("text").toString()
                .contains(QStringLiteral("不删除")));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("poolDeleteConfirmCancel")), "clicked"));
    QTRY_VERIFY(!deleteMask->property("visible").toBool());
    QCOMPARE(dispatchSpy.count(), 3); // createPool + ensurePoolReady + setDefaultPool
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("poolDeleteButton")), "clicked"));
    QTRY_VERIFY(deleteMask->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("poolDeleteConfirmOk")), "clicked"));
    QTRY_COMPARE(dispatchSpy.count(), 4);
    QCOMPARE(dispatchSpy.at(3).at(0).toString(), QStringLiteral("deletePool"));

    // 收尾：关闭存储池工具标签，复位默认池选择。
    m_shell->closeTab(QStringLiteral("tool:storage"));
    QTRY_VERIFY(m_shell->currentTab() != QStringLiteral("tool:storage"));
}

void TestQmlMatrix::test_isoLibraryEmptyStates()
{
    if (m_shell->currentTab() != QStringLiteral("home"))
        m_shell->activateTab(QStringLiteral("home"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("libToolIso")), "clicked"));
    QTRY_COMPARE(m_shell->currentTab(), QStringLiteral("tool:iso"));
    QTRY_VERIFY(obj(QStringLiteral("isoLibraryView")) != nullptr);

    // 场景 1：扫描目录存在但没有 ISO（空目录）→ 整页空态 + 管理扫描目录入口。
    QTemporaryDir emptyDir;
    QVERIFY(emptyDir.isValid());
    m_isoCtl->setScanDirsOverride({emptyDir.path()});
    m_isoCtl->refresh();
    QCOMPARE(m_isoCtl->entryCount(), 0);
    QTRY_VERIFY(obj(QStringLiteral("isoEmptyWide")) != nullptr
                && obj(QStringLiteral("isoEmptyWide"))->property("visible").toBool());
    QTRY_COMPARE(obj(QStringLiteral("isoEmptyTitle"))->property("text").toString(),
                 QStringLiteral("扫描目录里没有找到 ISO 镜像"));
    QVERIFY(obj(QStringLiteral("isoEmptyDesc"))->property("text").toString()
            .contains(QStringLiteral("已扫描 1 个可用目录")));
    QVERIFY(obj(QStringLiteral("isoEmptyPrimary"))->property("text").toString()
            .contains(QStringLiteral("管理扫描目录")));
    QVERIFY(obj(QStringLiteral("isoEmptySecondary"))->property("text").toString()
            .contains(QStringLiteral("刷新")));
    QVERIFY(obj(QStringLiteral("isoEmptyImport"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("isoScanDirChip_0")) != nullptr);
    QCOMPARE(obj(QStringLiteral("isoScanDirChip_0"))->property("height").toInt(), 24);

    // 空态主按钮 → 扫描目录弹层（展示当前扫描目录行与 0 个 ISO 状态）。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("isoEmptyPrimary")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("isoScanDirPopover")) != nullptr
                && obj(QStringLiteral("isoScanDirPopover"))->property("visible").toBool());
    QTRY_VERIFY(obj(QStringLiteral("isoPopDirRow_0")) != nullptr);
    QCOMPARE(obj(QStringLiteral("isoPopDirRow_0"))->property("path").toString(), emptyDir.path());
    QCOMPARE(obj(QStringLiteral("isoPopDirRow_0"))->property("isoCount").toInt(), 0);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("isoPopClose")), "clicked"));
    QTRY_VERIFY(!obj(QStringLiteral("isoScanDirPopover"))->property("visible").toBool());

    // 场景 2：尚未设置扫描目录 → 空态主按钮「添加扫描目录…」；失败时 Toast 报错并解除 pending。
    m_isoCtl->setScanDirsOverride(QStringList());
    m_isoCtl->refresh();
    QCOMPARE(m_isoCtl->scanDirStatus().size(), 0);
    QTRY_COMPARE(obj(QStringLiteral("isoEmptyTitle"))->property("text").toString(),
                 QStringLiteral("还没有设置扫描目录"));
    QVERIFY(obj(QStringLiteral("isoScanStripEmptyText")) != nullptr
            && obj(QStringLiteral("isoScanStripEmptyText"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("isoEmptyPrimary"))->property("text").toString()
            .contains(QStringLiteral("添加扫描目录")));
    QVERIFY(obj(QStringLiteral("isoEmptySecondary"))->property("text").toString()
            .contains(QStringLiteral("导入 ISO")));

    m_configCtl->setDirFileDialogServiceForTest(
        QStringLiteral("com.deepin.filemanager.filedialog.kvmtest.missing"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("isoEmptyPrimary")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("isoToast")) != nullptr
                && obj(QStringLiteral("isoToast"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("isoToast"))->property("message").toString()
            .contains(QStringLiteral("deepin 文件管理器")));
    QCOMPARE(obj(QStringLiteral("isoLibraryView"))->property("pendingDirAction").toString(), QString());
    m_configCtl->setDirFileDialogServiceForTest(QString());

    // 复原扫描根并关闭工具标签，避免影响后续 ISO 页用例。
    m_isoCtl->setScanDirsOverride({m_isoDir.path()});
    m_isoCtl->refresh();
    m_shell->closeTab(QStringLiteral("tool:iso"));
    QTRY_VERIFY(m_shell->currentTab() != QStringLiteral("tool:iso"));
}

void TestQmlMatrix::test_isoToolPage()
{
    if (m_shell->currentTab() != QStringLiteral("home"))
        m_shell->activateTab(QStringLiteral("home"));
    QSignalSpy dispatchSpy(m_isoCtl, &IsoController::actionDispatched);

    // 入口：库底部「ISO 库」按钮 → 单例工具标签。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("libToolIso")), "clicked"));
    QTRY_COMPARE(m_shell->currentTab(), QStringLiteral("tool:iso"));
    QTRY_VERIFY(obj(QStringLiteral("isoLibraryView")) != nullptr);
    const int tabCount = m_shell->tabs().size();
    m_shell->openToolTab(QStringLiteral("iso"));
    QCOMPARE(m_shell->tabs().size(), tabCount);

    // 注入存储池（含池内 ISO 卷）→ 列表计数徽标同步；扫描目录 override 到临时目录。
    libvirtdata::PoolDetail pool =
        makeQmlPool(QStringLiteral("isos"), QStringLiteral("/var/lib/libvirt/iso"), true, 100, 60);
    libvirtdata::PoolVolumeInfo poolVol;
    poolVol.name = QStringLiteral("pool-old.iso");
    poolVol.path = QStringLiteral("/var/lib/libvirt/iso/pool-old.iso");
    poolVol.format = QStringLiteral("raw");
    poolVol.capacityGiB = 5;
    poolVol.allocationGiB = 5;
    pool.volumes << poolVol;
    m_libvirt->poolsReady({pool});
    QTRY_COMPARE(m_isoCtl->poolNames().size(), 1);
    m_isoCtl->refresh();
    QTRY_COMPARE(m_isoCtl->entryCount(), 3);
    QTRY_VERIFY(obj(QStringLiteral("libToolIso"))->property("text").toString()
                .contains(QStringLiteral("3")));

    // 头部动作 + 筛选 chips + 搜索/排序 + 条目列表。
    QVERIFY(obj(QStringLiteral("isoImportButton")) != nullptr);
    QVERIFY(obj(QStringLiteral("isoDownloadButton")) != nullptr);
    QVERIFY(obj(QStringLiteral("isoRefreshButton")) != nullptr);
    QVERIFY(obj(QStringLiteral("isoSearch")) != nullptr);
    QVERIFY(obj(QStringLiteral("isoSort")) != nullptr);
    QTRY_VERIFY(obj(QStringLiteral("isoChip_all")) != nullptr
                && obj(QStringLiteral("isoChip_favorite")) != nullptr
                && obj(QStringLiteral("isoChip_recent")) != nullptr
                && obj(QStringLiteral("isoChip_windows")) != nullptr
                && obj(QStringLiteral("isoChip_linux")) != nullptr);
    QVERIFY(obj(QStringLiteral("isoChip_all"))->property("text").toString()
                .contains(QStringLiteral("3")));
    QVERIFY(obj(QStringLiteral("isoChip_windows"))->property("text").toString()
                .contains(QStringLiteral("1")));
    QVERIFY(obj(QStringLiteral("isoChip_linux"))->property("text").toString()
                .contains(QStringLiteral("1")));
    QTRY_VERIFY(obj(QStringLiteral("isoEntry_0")) != nullptr);

    // 分类 chip 过滤：Windows → 只剩 Win11_Qml.iso。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("isoChip_windows")), "clicked"));
    QTRY_COMPARE(m_isoCtl->sourceFilter(), QStringLiteral("windows"));
    QTRY_COMPARE(m_isoCtl->visibleEntries().size(), 1);
    QTRY_VERIFY(obj(QStringLiteral("isoEntry_0")) != nullptr
                && obj(QStringLiteral("isoEntry_0"))->property("fileName").toString()
                       == QStringLiteral("Win11_Qml.iso"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("isoChip_all")), "clicked"));
    QTRY_COMPARE(m_isoCtl->visibleEntries().size(), 3);

    // 选中 Linux 镜像：详情（名称/路径/来源/最近使用/SHA 初态）。
    m_isoCtl->select(m_isoLinuxPath);
    QTRY_VERIFY(obj(QStringLiteral("isoDetailName")) != nullptr
                && obj(QStringLiteral("isoDetailName"))->property("text").toString()
                       == QStringLiteral("ubuntu-qml.iso"));
    QVERIFY(obj(QStringLiteral("isoDetailPath"))->property("text").toString()
                .contains(m_isoDir.path()));
    QVERIFY(obj(QStringLiteral("isoDetailSource"))->property("text").toString()
                .contains(QStringLiteral("扫描目录")));
    QCOMPARE(obj(QStringLiteral("isoDetailSha"))->property("text").toString(),
             QStringLiteral("尚未计算"));
    QVERIFY(obj(QStringLiteral("isoDetailLastUsed"))->property("text").toString()
                == QStringLiteral("-"));
    QVERIFY(obj(QStringLiteral("isoImportToPoolButton"))->property("enabled").toBool());

    // 收藏切换：按钮文案/星标/计数/持久化。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("isoFavoriteButton")), "clicked"));
    QTRY_VERIFY(m_isoCtl->favorites().contains(m_isoLinuxPath));
    QTRY_COMPARE(obj(QStringLiteral("isoFavoriteButton"))->property("text").toString(),
                 QStringLiteral("取消收藏"));
    QTRY_VERIFY(obj(QStringLiteral("isoChip_favorite"))->property("text").toString()
                .contains(QStringLiteral("1")));

    // SHA-256 计算（后台线程）。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("isoShaButton")), "clicked"));
    QTRY_COMPARE(m_isoCtl->sha256State(), QStringLiteral("done"));
    QTRY_VERIFY(obj(QStringLiteral("isoDetailSha"))->property("text").toString()
                .length() == 64);
    QCOMPARE(obj(QStringLiteral("isoDetailSha"))->property("text").toString(),
             QStringLiteral("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));

    // 插入到虚拟机：目标详情（ubuntu 有光驱运行中 / win10 无光驱）→ 弹层门控 → 确认下发。
    libvirtdata::Snapshot snap;
    libvirtdata::DomainInfo dUbuntu;
    dUbuntu.name = QStringLiteral("ubuntu");
    dUbuntu.state = vmstate::PowerState::Running;
    libvirtdata::DomainInfo dWin;
    dWin.name = QStringLiteral("win10");
    dWin.state = vmstate::PowerState::Shutoff;
    snap.domains << dUbuntu << dWin;
    m_libvirt->snapshotReady(snap);
    libvirtdata::DomainDetail ubuntuDetail =
        makeQmlDetail(QStringLiteral("ubuntu"), vmstate::PowerState::Running);
    libvirtdata::DiskInfo cdrom;
    cdrom.target = QStringLiteral("sda");
    cdrom.bus = QStringLiteral("sata");
    cdrom.device = QStringLiteral("cdrom");
    cdrom.format = QStringLiteral("raw");
    ubuntuDetail.disks << cdrom;
    m_libvirt->domainDetailReady(QStringLiteral("ubuntu"), ubuntuDetail);
    m_libvirt->domainDetailReady(QStringLiteral("win10"),
                                 makeQmlDetail(QStringLiteral("win10"),
                                               vmstate::PowerState::Shutoff));

    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("isoInsertButton")), "clicked"));
    QObject *picker = obj(QStringLiteral("mediaPickerPopup"));
    QVERIFY(picker != nullptr);
    QTRY_VERIFY(picker->property("visible").toBool());
    QCOMPARE(picker->property("isoPath").toString(), m_isoLinuxPath);
    QTRY_VERIFY(obj(QStringLiteral("mediaTarget_ubuntu")) != nullptr
                && obj(QStringLiteral("mediaTarget_win10")) != nullptr);
    QVERIFY(obj(QStringLiteral("mediaTarget_ubuntu"))->property("enabled").toBool());
    QVERIFY(!obj(QStringLiteral("mediaTarget_win10"))->property("enabled").toBool());
    QVERIFY(obj(QStringLiteral("mediaTargetReason_win10"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("mediaTargetReason_win10"))->property("text").toString()
                .contains(QStringLiteral("光驱")));
    QVERIFY(obj(QStringLiteral("mediaIsoList")) != nullptr);
    QTRY_VERIFY(obj(QStringLiteral("mediaIso_0")) != nullptr);
    // 默认选中第一个可用目标（ubuntu），确认插入。
    QCOMPARE(picker->property("selectedTarget").toString(), QStringLiteral("ubuntu"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("mediaInsertButton")), "clicked"));
    QTRY_VERIFY(!picker->property("visible").toBool());
    QTRY_COMPARE(dispatchSpy.count(), 1);
    QCOMPARE(dispatchSpy.at(0).at(0).toString(), QStringLiteral("changeMedia"));
    const QVariantList changeArgs = dispatchSpy.at(0).at(1).value<QVariantList>();
    QCOMPARE(changeArgs.at(0).toString(), QStringLiteral("ubuntu"));
    QCOMPARE(changeArgs.at(1).toString(), m_isoLinuxPath);
    QTRY_VERIFY(obj(QStringLiteral("isoMountedBadge"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("isoMountedBadge"))->property("text").toString()
                .contains(QStringLiteral("ubuntu")));
    QTRY_VERIFY(obj(QStringLiteral("isoEjectButton"))->property("enabled").toBool());

    // 弹出光驱：下发 ejectMedia 并清掉挂载标记。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("isoEjectButton")), "clicked"));
    QTRY_COMPARE(dispatchSpy.count(), 2);
    QCOMPARE(dispatchSpy.at(1).at(0).toString(), QStringLiteral("ejectMedia"));
    QTRY_VERIFY(!obj(QStringLiteral("isoMountedBadge"))->property("visible").toBool());
    QTRY_VERIFY(!obj(QStringLiteral("isoEjectButton"))->property("enabled").toBool());

    // 导入 ISO 对话框：空路径被拒留窗；合法路径下发并关闭；完成后状态更新。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("isoImportButton")), "clicked"));
    QObject *dlg = obj(QStringLiteral("isoImportDialog"));
    QVERIFY(dlg != nullptr);
    QTRY_VERIFY(dlg->property("visible").toBool());
    QCOMPARE(dlg->property("mode").toString(), QStringLiteral("import"));
    QTRY_VERIFY(obj(QStringLiteral("isoImportPath")) != nullptr
                && obj(QStringLiteral("isoImportPool")) != nullptr);
    obj(QStringLiteral("isoImportPath"))->setProperty("text", QString());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("isoImportOk")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("isoImportError"))->property("text").toString()
                .contains(QStringLiteral("请选择")));
    QVERIFY(dlg->property("visible").toBool());
    obj(QStringLiteral("isoImportPath"))->setProperty("text", m_isoWinPath);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("isoImportOk")), "clicked"));
    QTRY_VERIFY(!dlg->property("visible").toBool());
    QTRY_COMPARE(dispatchSpy.count(), 3);
    QCOMPARE(dispatchSpy.at(2).at(0).toString(), QStringLiteral("importIso"));
    QVERIFY(m_isoCtl->importing());
    QTRY_VERIFY(obj(QStringLiteral("isoProgressBanner"))->property("visible").toBool());
    m_libvirt->isoImported(true, m_isoWinPath,
                           QStringLiteral("/var/lib/libvirt/images/Win11_Qml.iso"));
    QTRY_VERIFY(!m_isoCtl->importing());
    QVERIFY(m_isoCtl->statusMessage().contains(QStringLiteral("已导入 ISO")));
    QTRY_VERIFY(obj(QStringLiteral("isoStatus"))->property("text").toString()
                .contains(QStringLiteral("已导入 ISO")));
    QTRY_VERIFY(!obj(QStringLiteral("isoProgressBanner"))->property("visible").toBool());

    // 下载镜像对话框：模式切换 + URL 校验错误停留在对话框内。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("isoDownloadButton")), "clicked"));
    QTRY_VERIFY(dlg->property("visible").toBool());
    QCOMPARE(dlg->property("mode").toString(), QStringLiteral("download"));
    QTRY_VERIFY(obj(QStringLiteral("isoDownloadUrl")) != nullptr
                && obj(QStringLiteral("isoDownloadSha")) != nullptr
                && obj(QStringLiteral("isoDownloadName")) != nullptr);
    obj(QStringLiteral("isoDownloadUrl"))->setProperty("text", QStringLiteral("ftp://example.com/a.iso"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("isoImportOk")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("isoImportError"))->property("text").toString()
                .contains(QStringLiteral("http:// 或 https://")));
    QVERIFY(dlg->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("isoImportCancel")), "clicked"));
    QTRY_VERIFY(!dlg->property("visible").toBool());

    // ---- 扫描目录入口：范围条带 / 弹层 / 跳转首选项 / 目录对话框失败回退 ----
    QVERIFY(obj(QStringLiteral("isoScanDirsButton")) != nullptr);
    QVERIFY(obj(QStringLiteral("isoScanStrip")) != nullptr);
    QTRY_VERIFY(obj(QStringLiteral("isoScanDirChip_0")) != nullptr);
    QVERIFY(obj(QStringLiteral("isoManageDirsButton")) != nullptr);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("isoScanDirsButton")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("isoScanDirPopover")) != nullptr
                && obj(QStringLiteral("isoScanDirPopover"))->property("visible").toBool());
    QTRY_VERIFY(obj(QStringLiteral("isoPopDirRow_0")) != nullptr);
    QCOMPARE(obj(QStringLiteral("isoPopDirRow_0"))->property("path").toString(), m_isoDir.path());
    QVERIFY(obj(QStringLiteral("isoPopAddDir")) != nullptr);
    QVERIFY(obj(QStringLiteral("isoPopOpenPrefs")) != nullptr);

    // 弹层 → 「打开首选项 · ISO 库与下载」直接定位到 ISO 库与下载分类。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("isoPopOpenPrefs")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("preferencesDialogHost")) != nullptr
                && obj(QStringLiteral("preferencesDialogHost"))->property("visible").toBool());
    QTRY_VERIFY(obj(QStringLiteral("prefScanGroup")) != nullptr);
    QTRY_VERIFY(!obj(QStringLiteral("isoScanDirPopover"))->property("visible").toBool());
    obj(QStringLiteral("preferencesDialogHost"))->setProperty("visible", false);
    QTRY_VERIFY(!obj(QStringLiteral("preferencesDialogHost"))->property("visible").toBool());

    // 目录选择失败：页内 Toast 明确报错并解除 pending（不会卡住后续按钮）。
    m_configCtl->setDirFileDialogServiceForTest(
        QStringLiteral("com.deepin.filemanager.filedialog.kvmtest.missing"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("isoScanDirsButton")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("isoPopAddDir")) != nullptr
                && obj(QStringLiteral("isoScanDirPopover"))->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("isoPopAddDir")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("isoToast")) != nullptr
                && obj(QStringLiteral("isoToast"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("isoToast"))->property("message").toString()
            .contains(QStringLiteral("deepin 文件管理器")));
    QCOMPARE(obj(QStringLiteral("isoLibraryView"))->property("pendingDirAction").toString(), QString());
    m_configCtl->setDirFileDialogServiceForTest(QString());
    // 关闭弹层，避免影响后续收尾。
    if (obj(QStringLiteral("isoScanDirPopover"))->property("visible").toBool())
        QMetaObject::invokeMethod(obj(QStringLiteral("isoPopClose")), "clicked");

    // 收尾：复位筛选并关闭工具标签。
    m_isoCtl->setSourceFilter(QStringLiteral("all"));
    m_isoCtl->setQuery(QString());
    m_shell->closeTab(QStringLiteral("tool:iso"));
    QTRY_VERIFY(m_shell->currentTab() != QStringLiteral("tool:iso"));
}


static env::CardResult makeEnvCard(env::Card card, env::State state,
                                   env::Guidance guidance = env::Guidance::None,
                                   const QString &detail = QString())
{
    env::CardResult result;
    result.card = card;
    result.state = state;
    result.guidance = guidance;
    result.detail = detail;
    return result;
}

void TestQmlMatrix::test_envManagerPage()
{
    // 注入九卡：8 绿 + 组件包红（一键安装）；Shell/库/主页同步未就绪态。
    QVector<env::CardResult> cards;
    cards << makeEnvCard(env::Card::CpuVirt, env::State::Green)
          << makeEnvCard(env::Card::KvmModule, env::State::Green)
          << makeEnvCard(env::Card::DevKvm, env::State::Green)
          << makeEnvCard(env::Card::Packages, env::State::Red, env::Guidance::InstallPackages,
                         QStringLiteral("缺少 swtpm"))
          << makeEnvCard(env::Card::Libvirtd, env::State::Green)
          << makeEnvCard(env::Card::Groups, env::State::Green)
          << makeEnvCard(env::Card::DefaultNet, env::State::Green)
          << makeEnvCard(env::Card::DefaultPool, env::State::Green)
          << makeEnvCard(env::Card::Win11Ready, env::State::Green);
    env::HostInfo host;
    host.threads = 16;
    host.memTotalKiB = 30ull * 1024 * 1024;
    m_envCtl->applyLibvirtCards({});
    m_envCtl->setLocalOverride(cards, host);
    m_envCtl->refresh();
    QVERIFY(!m_shell->envReady());
    QCOMPARE(m_shell->envMissingCount(), 1);

    m_shell->activateTab(QStringLiteral("home"));
    QTRY_VERIFY(obj(QStringLiteral("envStrip")) != nullptr
                && obj(QStringLiteral("envStrip"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("envStripText"))->property("text").toString()
                .contains(QStringLiteral("组件包")));
    QVERIFY(obj(QStringLiteral("envChipText"))->property("text").toString().contains(QStringLiteral("1")));
    QString libEnvText = obj(QStringLiteral("libToolEnv")) != nullptr
                             ? obj(QStringLiteral("libToolEnv"))->property("text").toString() : QString();
    QVERIFY2(libEnvText.contains(QStringLiteral("8/9")), qPrintable(libEnvText));

    // 打开环境管家工具标签（单例）：头部徽标/按钮/九卡。
    m_shell->openToolTab(QStringLiteral("env"));
    QTRY_VERIFY(obj(QStringLiteral("envManagerView")) != nullptr);
    m_shell->openToolTab(QStringLiteral("env"));
    int envTabCount = 0;
    for (const QVariant &tab : m_shell->tabs()) {
        if (tab.toMap().value(QStringLiteral("tabId")).toString() == QStringLiteral("tool:env"))
            ++envTabCount;
    }
    QCOMPARE(envTabCount, 1);

    QTRY_VERIFY(obj(QStringLiteral("envSummaryBadge")) != nullptr
                && obj(QStringLiteral("envSummaryBadge"))->property("text").toString()
                       .contains(QStringLiteral("8 / 9")));
    QVERIFY(obj(QStringLiteral("envRefreshButton")) != nullptr);
    QVERIFY(obj(QStringLiteral("envInstallButton")) != nullptr
            && obj(QStringLiteral("envInstallButton"))->property("enabled").toBool());
    QVERIFY(obj(QStringLiteral("envInstallPanel")) != nullptr);
    QVERIFY(obj(QStringLiteral("envInstallTitle"))->property("text").toString()
                .contains(QStringLiteral("qemu-system-x86")));

    const QStringList cardKeys{
        QStringLiteral("cpuVirt"), QStringLiteral("kvmModule"), QStringLiteral("devKvm"),
        QStringLiteral("packages"), QStringLiteral("libvirtd"), QStringLiteral("groups"),
        QStringLiteral("defaultNet"), QStringLiteral("defaultPool"), QStringLiteral("win11Ready")
    };
    for (const QString &key : cardKeys)
        QVERIFY2(obj(QStringLiteral("envCard_") + key) != nullptr, qPrintable(key));
    QObject *packagesCard = obj(QStringLiteral("envCard_packages"));
    QCOMPARE(packagesCard->property("title").toString(), QStringLiteral("组件包"));
    QCOMPARE(packagesCard->property("state").toString(), QStringLiteral("red"));
    QCOMPARE(packagesCard->property("stateText").toString(), QStringLiteral("需处理"));
    QCOMPARE(packagesCard->property("detail").toString(), QStringLiteral("缺少 swtpm"));
    QVERIFY(packagesCard->property("guidance").toString().contains(QStringLiteral("一键安装")));
    QCOMPARE(packagesCard->property("actionLabel").toString(), QStringLiteral("一键安装"));
    QVERIFY(packagesCard->property("actionEnabled").toBool());
    QVERIFY(obj(QStringLiteral("envCardAction_packages")) != nullptr
            && obj(QStringLiteral("envCardAction_packages"))->property("visible").toBool());
    QObject *cpuCard = obj(QStringLiteral("envCard_cpuVirt"));
    QCOMPARE(cpuCard->property("state").toString(), QStringLiteral("green"));
    QVERIFY(cpuCard->property("detail").toString().contains(QStringLiteral("硬件虚拟化")));
    QVERIFY(obj(QStringLiteral("envCardAction_cpuVirt"))->property("visible").toBool() == false);

    // 阶段/进度信号 → 面板文案（不触发真实安装）。
    m_envOrch->stageChanged(setup::Stage::S1_Installing, QStringLiteral("正在安装 KVM 组件…"));
    m_envOrch->progressChanged(40, QStringLiteral("qemu-system-x86"));
    QTRY_VERIFY(obj(QStringLiteral("envStageText")) != nullptr
                && obj(QStringLiteral("envStageText"))->property("text").toString()
                       .contains(QStringLiteral("安装")));
    QTRY_VERIFY(obj(QStringLiteral("envProgressText")) != nullptr
                && obj(QStringLiteral("envProgressText"))->property("text").toString()
                       .contains(QStringLiteral("qemu-system-x86")));
    QVERIFY(obj(QStringLiteral("envProgressText"))->property("visible").toBool());

    // 重启/重登横幅 + 关闭。
    m_envOrch->rebootRequired();
    QTRY_VERIFY(obj(QStringLiteral("envBanner")) != nullptr
                && obj(QStringLiteral("envBanner"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("envBanner"))->property("message").toString()
                .contains(QStringLiteral("重启")));
    m_envOrch->reloginRequired();
    QTRY_VERIFY(obj(QStringLiteral("envBanner"))->property("message").toString()
                .contains(QStringLiteral("权限已写入")));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("envBannerDismissButton")), "clicked"));
    QTRY_VERIFY(!obj(QStringLiteral("envBanner"))->property("visible").toBool());

    // 修复进度/结果/日志。
    m_envOrch->repairStarted(3);
    m_envOrch->repairProgress(2, 3, QStringLiteral("加入 libvirt/kvm 用户组"));
    QTRY_VERIFY(obj(QStringLiteral("envProgressText"))->property("text").toString()
                .contains(QStringLiteral("2/3")));
    m_envOrch->repairFinished(true, QStringLiteral("修复完成"), {QStringLiteral("note-qml")});
    QTRY_VERIFY(obj(QStringLiteral("envNoticeText")) != nullptr
                && obj(QStringLiteral("envNoticeText"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("envNoticeText"))->property("text").toString()
                .contains(QStringLiteral("修复完成")));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("envLogToggle")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("envLogText")) != nullptr
                && obj(QStringLiteral("envLogText"))->property("text").toString()
                       .contains(QStringLiteral("note-qml")));

    // 卸载预检遮罩：运行中虚拟机阻止确认；取消关闭。
    repair::UninstallPrecheck pre;
    pre.libvirtAvailable = true;
    pre.volumeCount = 2;
    pre.volumeGiB = 12;
    pre.runningDomains << QStringLiteral("win10");
    pre.decision.removePackages = true;
    pre.decision.explain = QStringLiteral("detect-consumer");
    m_envOrch->uninstallPrecheckReady(pre);
    QTRY_VERIFY(obj(QStringLiteral("envUninstallOverlay")) != nullptr
                && obj(QStringLiteral("envUninstallOverlay"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("envUninstallSummary"))->property("text").toString()
                .contains(QStringLiteral("12")));
    QVERIFY(obj(QStringLiteral("envUninstallBlocked"))->property("visible").toBool());
    QVERIFY(!obj(QStringLiteral("envUninstallConfirm"))->property("enabled").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("envUninstallCancel")), "clicked"));
    QTRY_VERIFY(!obj(QStringLiteral("envUninstallOverlay"))->property("visible").toBool());

    // 全部就绪：Shell/库/主页同步恢复。
    QVector<env::CardResult> allGreen;
    const env::Card order[] = {env::Card::CpuVirt, env::Card::KvmModule, env::Card::DevKvm,
                               env::Card::Packages, env::Card::Libvirtd, env::Card::Groups,
                               env::Card::DefaultNet, env::Card::DefaultPool,
                               env::Card::Win11Ready};
    for (env::Card card : order)
        allGreen << makeEnvCard(card, env::State::Green);
    m_envCtl->setLocalOverride(allGreen, host);
    m_envCtl->refresh();
    QTRY_VERIFY(m_shell->envReady());
    QCOMPARE(m_shell->envMissingCount(), 0);
    QTRY_VERIFY(obj(QStringLiteral("libToolEnv"))->property("text").toString()
                .contains(QStringLiteral("9/9")));
    m_shell->activateTab(QStringLiteral("home"));
    QTRY_VERIFY(obj(QStringLiteral("envStrip")) != nullptr
                && !obj(QStringLiteral("envStrip"))->property("visible").toBool());
    m_shell->closeTab(QStringLiteral("tool:env"));
}

void TestQmlMatrix::test_createWizard()
{
    // 文件夹持久化（qmldir 默认路径由 XDG_DATA_HOME 隔离）。
    QFile::remove(vmorg::defaultFilePath());
    vmorg::Store store;
    vmorg::Data org;
    vmorg::Folder folder;
    folder.name = QStringLiteral("work");
    org.folders << folder;
    QVERIFY(store.save(org));

    libvirtdata::Snapshot snap;
    libvirtdata::PoolInfo isos;
    isos.name = QStringLiteral("isos");
    isos.active = true;
    isos.availableGiB = 30;
    snap.pools << isos;
    libvirtdata::PoolInfo pool;
    pool.name = QStringLiteral("default");
    pool.active = true;
    pool.autostart = true;
    pool.availableGiB = 300;
    snap.pools << pool;
    libvirtdata::DomainInfo existing;
    existing.name = QStringLiteral("existing-vm");
    existing.state = vmstate::PowerState::Shutoff;
    snap.domains << existing;
    libvirtdata::NetworkInfo defaultNet;
    defaultNet.name = QStringLiteral("default");
    defaultNet.active = true;
    defaultNet.autostart = true;
    snap.networks << defaultNet;
    libvirtdata::NetworkInfo labNet;
    labNet.name = QStringLiteral("lab-net");
    labNet.active = true;
    labNet.autostart = false;
    snap.networks << labNet;
    m_libvirt->snapshotReady(snap);

    m_shell->activateTab(QStringLiteral("home"));
    QTRY_VERIFY(obj(QStringLiteral("homeQuickCreate")) != nullptr);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("homeQuickCreate")), "clicked"));
    QObject *dialog = obj(QStringLiteral("createWizardHost"));
    QVERIFY(dialog != nullptr);
    QTRY_VERIFY(dialog->property("visible").toBool());

    // 第 1 步：配置类型（典型默认；可切自定义再切回）；6 步 stepper + 上一步/下一步禁用态。
    QTRY_VERIFY(obj(QStringLiteral("wizardTypeStep")) != nullptr);
    QCOMPARE(childrenByPrefix(QStringLiteral("wizardStep_")).size(), 6);
    QVERIFY(!obj(QStringLiteral("wizardBack"))->property("enabled").toBool());
    QVERIFY(obj(QStringLiteral("wizardNext"))->property("enabled").toBool());
    QCOMPARE(obj(QStringLiteral("wizardNext"))->property("text").toString(),
             QStringLiteral("下一步"));
    QVERIFY(obj(QStringLiteral("wizardTypeTypical"))->property("checked").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("wizardTypeCustom")), "clicked"));
    QTRY_COMPARE(m_wizardCtl->configType(), QStringLiteral("custom"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("wizardTypeTypical")), "clicked"));
    QTRY_COMPARE(m_wizardCtl->configType(), QStringLiteral("typical"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("wizardNext")), "clicked"));

    // 第 2 步：安装介质（未选 ISO 阻止前进；稍后安装通过）。
    QTRY_VERIFY(obj(QStringLiteral("wizardMediaStep")) != nullptr);
    QVERIFY(obj(QStringLiteral("wizardBack"))->property("enabled").toBool());
    QVERIFY(obj(QStringLiteral("wizardIsoPath")) != nullptr);
    QVERIFY(obj(QStringLiteral("wizardIsoLibrary")) != nullptr);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("wizardNext")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("wizardError"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("wizardError"))->property("text").toString()
                .contains(QStringLiteral("ISO")));
    QCOMPARE(m_wizardCtl->step(), 1);
    obj(QStringLiteral("wizardLaterIso"))->setProperty("checked", true);
    QTRY_VERIFY(m_wizardCtl->isoLater());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("wizardNext")), "clicked"));

    // 第 3 步：客户机操作系统（手动选择 Win11 + UEFI/TPM 提示）。
    QTRY_VERIFY(obj(QStringLiteral("wizardOsStep")) != nullptr);
    QVERIFY(obj(QStringLiteral("wizardOs_windows11")) != nullptr);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("wizardOs_windows11")), "clicked"));
    QTRY_COMPARE(m_wizardCtl->os(), QStringLiteral("windows11"));
    QTRY_VERIFY(obj(QStringLiteral("wizardFirmwareBadge"))->property("text").toString()
                .contains(QStringLiteral("UEFI")));
    QVERIFY(obj(QStringLiteral("wizardOsHint"))->property("text").toString()
                .contains(QStringLiteral("TPM")));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("wizardNext")), "clicked"));

    // 第 4 步：名称和位置（空名/重复校验停留；默认池 + 文件夹）。
    QTRY_VERIFY(obj(QStringLiteral("wizardLocationStep")) != nullptr);
    QVERIFY(obj(QStringLiteral("wizardName")) != nullptr);
    QVERIFY(obj(QStringLiteral("wizardFolder")) != nullptr);
    QVERIFY(obj(QStringLiteral("wizardPool")) != nullptr);
    QCOMPARE(m_wizardCtl->poolName(), QStringLiteral("default"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("wizardNext")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("wizardError"))->property("text").toString()
                .contains(QStringLiteral("名称")));
    QCOMPARE(m_wizardCtl->step(), 3);
    QVERIFY(obj(QStringLiteral("wizardNameHint")) != nullptr);
    obj(QStringLiteral("wizardName"))->setProperty("text", QStringLiteral("中文虚拟机"));
    QTRY_VERIFY(m_wizardCtl->nameError().contains(QStringLiteral("中文")));
    QVERIFY(obj(QStringLiteral("wizardNameHint"))->property("text").toString()
                .contains(QStringLiteral("中文")));
    obj(QStringLiteral("wizardName"))->setProperty("text", QStringLiteral("qml-vm"));
    QTRY_COMPARE(m_wizardCtl->name(), QStringLiteral("qml-vm"));
    QTRY_VERIFY(m_wizardCtl->nameError().isEmpty());
    m_wizardCtl->setFolder(QStringLiteral("work"));
    QTRY_VERIFY(m_wizardCtl->folders().contains(QStringLiteral("work")));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("wizardNext")), "clicked"));

    // 第 5 步：硬件（宿主资源；典型隐藏显卡，自定义显示）。
    QTRY_VERIFY(obj(QStringLiteral("wizardHardwareStep")) != nullptr);
    QVERIFY(obj(QStringLiteral("wizardHostText"))->property("text").toString()
                .contains(QStringLiteral("8 核")));
    QVERIFY(!obj(QStringLiteral("wizardVideo"))->property("visible").toBool());
    m_wizardCtl->setConfigType(QStringLiteral("custom"));
    QTRY_VERIFY(obj(QStringLiteral("wizardVideo"))->property("visible").toBool());
    m_wizardCtl->setVcpu(4);
    m_wizardCtl->setMemoryMiB(8192);
    m_wizardCtl->setDiskGiB(80);
    m_wizardCtl->setVideoModel(QStringLiteral("virtio"));
    QTRY_COMPARE(obj(QStringLiteral("wizardVcpu"))->property("value").toInt(), 4);
    QTRY_COMPARE(obj(QStringLiteral("wizardMemory"))->property("value").toInt(), 8192);
    QVERIFY(obj(QStringLiteral("wizardVcpu"))->property("editable").toBool());
    QVERIFY(obj(QStringLiteral("wizardMemory"))->property("editable").toBool());
    QVERIFY(obj(QStringLiteral("wizardDisk"))->property("editable").toBool());
    // 内存单位切换：GB 显示等值数值与 MiB 换算提示，切回 MiB 后恢复。
    QVERIFY(obj(QStringLiteral("wizardMemoryUnit")) != nullptr);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("wizardMemoryUnit")), "activated",
                                      Q_ARG(int, 1)));
    QTRY_COMPARE(m_wizardCtl->memoryUnit(), QStringLiteral("GB"));
    QTRY_COMPARE(obj(QStringLiteral("wizardMemory"))->property("value").toDouble(), 8.0);
    QTRY_VERIFY(obj(QStringLiteral("wizardMemoryEquivalent"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("wizardMemoryEquivalent"))->property("text").toString()
                .contains(QStringLiteral("8192 MB")));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("wizardMemoryUnit")), "activated",
                                      Q_ARG(int, 0)));
    QTRY_COMPARE(m_wizardCtl->memoryUnit(), QStringLiteral("MiB"));
    QTRY_COMPARE(obj(QStringLiteral("wizardMemory"))->property("value").toInt(), 8192);
    // 网络可选择本机其他虚拟网络。
    QVERIFY(obj(QStringLiteral("wizardNetwork")) != nullptr);
    QCOMPARE(m_wizardCtl->networks().size(), 2);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("wizardNetwork")), "activated",
                                      Q_ARG(int, 1)));
    QTRY_COMPARE(m_wizardCtl->network(), QStringLiteral("lab-net"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("wizardNext")), "clicked"));

    // 第 6 步：摘要 + 完成创建（失败停留可重试；成功关闭并打开 VM 标签）。
    QTRY_VERIFY(obj(QStringLiteral("wizardSummaryStep")) != nullptr);
    const QString summary = obj(QStringLiteral("wizardSummary"))->property("text").toString();
    QVERIFY(summary.contains(QStringLiteral("qml-vm")));
    QVERIFY(summary.contains(QStringLiteral("Windows 11")));
    QVERIFY(summary.contains(QStringLiteral("自定义")));
    QVERIFY(summary.contains(QStringLiteral("8192 MiB")));
    QVERIFY(summary.contains(QStringLiteral("80 GiB")));
    QVERIFY(summary.contains(QStringLiteral("work")));
    QVERIFY(summary.contains(QStringLiteral("lab-net")));
    QCOMPARE(obj(QStringLiteral("wizardNext"))->property("text").toString(),
             QStringLiteral("完成"));

    QSignalSpy dispatchSpy(m_wizardCtl, &WizardController::actionDispatched);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("wizardNext")), "clicked"));
    QTRY_COMPARE(dispatchSpy.count(), 1);
    QCOMPARE(dispatchSpy.at(0).at(0).toString(), QStringLiteral("createDomain"));
    const QVariantList args = dispatchSpy.at(0).at(1).toList();
    QCOMPARE(args.at(0).toString(), QStringLiteral("qml-vm"));
    QCOMPARE(args.at(1).toString(), QStringLiteral("default"));
    QCOMPARE(args.at(6).toString(), QStringLiteral("custom"));
    QCOMPARE(args.at(7).toString(), QStringLiteral("work"));
    QTRY_VERIFY(obj(QStringLiteral("wizardProgressPanel"))->property("visible").toBool());
    QTRY_VERIFY(!obj(QStringLiteral("wizardNext"))->property("enabled").toBool());
    QVERIFY(obj(QStringLiteral("wizardNext"))->property("text").toString()
                .contains(QStringLiteral("创建中")));
    m_libvirt->importProgress(60, QStringLiteral("正在导入 ISO…"));
    QTRY_VERIFY(obj(QStringLiteral("wizardProgressText"))->property("text").toString()
                .contains(QStringLiteral("导入")));
    m_libvirt->domainCreated(false, QStringLiteral("Permission denied"), QString());
    QTRY_VERIFY(obj(QStringLiteral("wizardError"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("wizardError"))->property("text").toString()
                .contains(QStringLiteral("权限不足")));
    QVERIFY(dialog->property("visible").toBool());
    QVERIFY(!obj(QStringLiteral("wizardProgressPanel"))->property("visible").toBool());
    QTRY_VERIFY(obj(QStringLiteral("wizardNext"))->property("enabled").toBool());

    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("wizardNext")), "clicked"));
    QTRY_COMPARE(dispatchSpy.count(), 2);
    m_libvirt->domainCreated(true, QStringLiteral("已创建：qml-vm"), QStringLiteral("qml-vm"));
    QTRY_VERIFY(!dialog->property("visible").toBool());
    QTRY_COMPARE(m_shell->currentTab(), QStringLiteral("vm:qml-vm"));
    bool hasVmTab = false;
    for (const QVariant &tab : m_shell->tabs()) {
        if (tab.toMap().value(QStringLiteral("tabId")).toString() == QStringLiteral("vm:qml-vm"))
            hasVmTab = true;
    }
    QVERIFY(hasVmTab);
    QCOMPARE(store.load().assignments.value(QStringLiteral("qml-vm")), QStringLiteral("work"));
    // 创建成功后持久化向导选择的客户机系统名（供列表/摘要显示）。
    {
        QSettings settings;
        const QString osName = settings.value(QStringLiteral("vmMeta/osName/qml-vm")).toString();
        QVERIFY2(!osName.isEmpty(), "wizard should persist guest OS name metadata");
        QCOMPARE(osName, m_wizardCtl->osLabel());
        settings.remove(QStringLiteral("vmMeta/osName/qml-vm"));
    }
}


void TestQmlMatrix::test_entryWiring()
{
    auto *win = qobject_cast<QQuickWindow *>(m_root);
    QVERIFY(win != nullptr);

    // 经 libvirt 信号喂快照：VmController 与 IsoController 同步刷新（目标列表含 ubuntu）。
    {
        libvirtdata::Snapshot snap;
        snap.domains = {makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                        makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)};
        m_libvirt->snapshotReady(snap);
        QCoreApplication::processEvents();
    }
    libvirtdata::PoolDetail pool;
    pool.name = QStringLiteral("default");
    pool.path = QStringLiteral("/var/lib/libvirt/images");
    pool.active = true;
    pool.availableGiB = 50;
    pool.capacityGiB = 100;
    m_libvirt->poolsReady({pool});
    QTRY_VERIFY(!m_storageCtl->pools().isEmpty());

    // 1) 主工具栏“更换 ISO” → 主窗口公共 MediaPickerPopup，目标默认选中当前 VM。
    m_shell->selectDomain(QStringLiteral("ubuntu"));
    QTRY_COMPARE(m_shell->activeVmPowerState(), QStringLiteral("running"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("toolIso")), "clicked"));
    QObject *picker = obj(QStringLiteral("mainMediaPicker"));
    QVERIFY2(picker != nullptr, "main media picker should exist");
    QTRY_VERIFY(picker->property("visible").toBool());
    QCOMPARE(picker->property("selectedTarget").toString(), QStringLiteral("ubuntu"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("mainmediaPickerCancel")), "clicked"));
    QTRY_VERIFY(!picker->property("visible").toBool());

    // 2) 帮助 › 关于 → AboutDialog（版本来自 applicationVersion）。
    QVERIFY(QMetaObject::invokeMethod(m_shell, "aboutRequested"));
    QObject *about = obj(QStringLiteral("aboutDialogHost"));
    QVERIFY(about != nullptr);
    QTRY_VERIFY(about->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("aboutTitle"))->property("text").toString()
            .contains(QStringLiteral("KVM")));
    QVERIFY(obj(QStringLiteral("aboutVersion"))->property("text").toString()
            .contains(QStringLiteral(APP_VERSION)));
    QVERIFY(obj(QStringLiteral("aboutAuthor")) != nullptr);
    QVERIFY(obj(QStringLiteral("aboutAuthor"))->property("text").toString()
            .contains(QStringLiteral("Feelup")));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("aboutClose")), "clicked"));
    QTRY_VERIFY(!about->property("visible").toBool());

    // 3) viewRequested：适应窗口到达控制台；全屏切换窗口状态。
    m_shell->openVmTab(QStringLiteral("ubuntu"));
    QTRY_VERIFY(obj(QStringLiteral("consoleView")) != nullptr);
    QObject *consoleView = obj(QStringLiteral("consoleView"));
    consoleView->setProperty("zoom", 1.5);
    consoleView->setProperty("fitToView", false);
    QVERIFY(QMetaObject::invokeMethod(m_shell, "viewRequested",
                                      Q_ARG(QString, QStringLiteral("fit"))));
    QTRY_COMPARE(consoleView->property("zoom").toDouble(), 1.0);
    QVERIFY(consoleView->property("fitToView").toBool());
    QVERIFY(consoleView->property("statusText").toString().contains(QStringLiteral("适应窗口")));

    // 3.1) 工具栏“适应窗口 ▾”下拉：顶部为适应窗口，下方常用分辨率可发送到客户机。
    QObject *toolFit = obj(QStringLiteral("toolFit"));
    QObject *fitMenu = obj(QStringLiteral("toolFitMenu"));
    QVERIFY2(toolFit != nullptr && fitMenu != nullptr, "fit toolbar button / menu should exist");
    QVERIFY(QMetaObject::invokeMethod(toolFit, "clicked"));
    QTRY_VERIFY(fitMenu->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("toolFitAuto")) != nullptr);
    QVERIFY(obj(QStringLiteral("toolFitRes_1920x1080")) != nullptr);
    QVERIFY(obj(QStringLiteral("toolFitRes_1280x720")) != nullptr);
    QSignalSpy viewSpy(m_shell, &ShellState::viewRequested);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("toolFitRes_1920x1080")), "clicked"));
    QTRY_VERIFY(viewSpy.count() >= 1);
    QCOMPARE(viewSpy.last().at(0).toString(), QStringLiteral("resolution:1920x1080"));
    QTRY_VERIFY(!fitMenu->property("visible").toBool());
    QTRY_VERIFY(!consoleView->property("autoSyncResolution").toBool());
    QCOMPARE(consoleView->property("manualResolution").toString(), QStringLiteral("1920x1080"));
    QVERIFY(consoleView->property("statusText").toString().contains(QStringLiteral("1920×1080")));
    QVERIFY(QMetaObject::invokeMethod(toolFit, "clicked"));
    QTRY_VERIFY(fitMenu->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("toolFitAuto")), "clicked"));
    QTRY_VERIFY(!fitMenu->property("visible").toBool());
    QTRY_VERIFY(consoleView->property("autoSyncResolution").toBool());
    QCOMPARE(consoleView->property("manualResolution").toString(), QString());
    QVERIFY(consoleView->property("statusText").toString().contains(QStringLiteral("适应窗口")));

    win->show();
    QVERIFY(QTest::qWaitForWindowExposed(win));
    QVERIFY(QMetaObject::invokeMethod(m_shell, "viewRequested",
                                      Q_ARG(QString, QStringLiteral("fullscreen"))));
    QTRY_VERIFY(m_root->property("consoleFullscreen").toBool());
    QVERIFY(QMetaObject::invokeMethod(m_shell, "viewRequested",
                                      Q_ARG(QString, QStringLiteral("fullscreen"))));
    QTRY_VERIFY(!m_root->property("consoleFullscreen").toBool());

    m_shell->closeTab(QStringLiteral("vm:ubuntu"));
    QTRY_VERIFY(obj(QStringLiteral("consoleView")) == nullptr);

    // 4) 导入虚拟机入口：备份目录检查 → 进度 → 成功关闭 / 失败回显。
    QTemporaryDir backup;
    QVERIFY(backup.isValid());
    {
        QFile xml(backup.filePath(QStringLiteral("domain.xml")));
        QVERIFY(xml.open(QIODevice::WriteOnly));
        xml.write("<domain type='kvm'><name>demo</name><devices>"
                  "<disk type='file' device='disk'>"
                  "<source file='/var/lib/libvirt/images/demo.qcow2'/>"
                  "<target dev='vda'/></disk></devices></domain>");
        xml.close();
        QFile disk(backup.filePath(QStringLiteral("demo-1.qcow2")));
        QVERIFY(disk.open(QIODevice::WriteOnly));
        disk.write("diskdata");
        disk.close();
    }

    QVERIFY(QMetaObject::invokeMethod(m_shell, "importRequested"));
    QObject *importDialog = obj(QStringLiteral("importDialogHost"));
    QVERIFY(importDialog != nullptr);
    QTRY_VERIFY(importDialog->property("visible").toBool());

    obj(QStringLiteral("importDirField"))->setProperty("text", backup.path());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("importInspectButton")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("importSourceText"))->property("text").toString()
                .contains(QStringLiteral("demo")));
    QVERIFY(obj(QStringLiteral("importSourceText"))->property("text").toString()
            .contains(QStringLiteral("1 块磁盘")));
    QCOMPARE(obj(QStringLiteral("importNameField"))->property("text").toString(),
             QStringLiteral("demo-restored"));
    QTRY_VERIFY(obj(QStringLiteral("importOk"))->property("enabled").toBool());

    // 控制器校验：重名/空名拒绝；检查备份返回 ok。
    QVERIFY(!m_vm->importBackup(backup.path(), QStringLiteral("ubuntu"),
                                QStringLiteral("default")).isEmpty());
    QVERIFY(!m_vm->importBackup(backup.path(), QString(), QStringLiteral("default")).isEmpty());
    QVERIFY(m_vm->inspectBackup(backup.path()).value(QStringLiteral("ok")).toBool());

    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("importOk")), "clicked"));
    QTRY_VERIFY(m_vm->importing());
    QTRY_VERIFY(obj(QStringLiteral("importProgressPanel"))->property("visible").toBool());
    m_libvirt->importProgress(40, QStringLiteral("正在复制磁盘…"));
    QTRY_VERIFY(obj(QStringLiteral("importProgressText"))->property("text").toString()
                .contains(QStringLiteral("复制磁盘")));
    m_libvirt->operationFinished(true, QStringLiteral("已导入恢复：demo-restored"));
    QTRY_VERIFY(!m_vm->importing());
    QTRY_VERIFY(!importDialog->property("visible").toBool());

    // 失败分支：错误显示在对话框内且保持打开。
    QVERIFY(QMetaObject::invokeMethod(m_shell, "importRequested"));
    QTRY_VERIFY(importDialog->property("visible").toBool());
    obj(QStringLiteral("importDirField"))->setProperty("text", backup.path());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("importInspectButton")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("importOk"))->property("enabled").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("importOk")), "clicked"));
    QTRY_VERIFY(m_vm->importing());
    m_libvirt->operationFinished(false, QStringLiteral("磁盘空间不足"));
    QTRY_VERIFY(!m_vm->importing());
    QTRY_VERIFY(importDialog->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("importError"))->property("text").toString()
            .contains(QStringLiteral("空间不足")));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("importCancel")), "clicked"));
    QTRY_VERIFY(!importDialog->property("visible").toBool());
}

void TestQmlMatrix::test_languagePersistence()
{
    const QString originalMode = m_config->languageMode();

    // 首选项 › 常规 › 语言：点击 English → 运行时即时切换，并经 AppConfig 持久化。
    QVERIFY(QMetaObject::invokeMethod(m_shell, "preferencesRequested"));
    QObject *prefs = obj(QStringLiteral("preferencesDialogHost"));
    QVERIFY(prefs != nullptr);
    QTRY_VERIFY(prefs->property("visible").toBool());
    QTRY_VERIFY(obj(QStringLiteral("lang_en_US")) != nullptr);
    QObject *enBtn = obj(QStringLiteral("lang_en_US"));
    QObject *zhBtn = obj(QStringLiteral("lang_zh_CN"));
    QVERIFY2(enBtn != nullptr && zhBtn != nullptr, "language buttons should exist");

    QVERIFY(QMetaObject::invokeMethod(enBtn, "clicked"));
    QTRY_COMPARE(m_i18n->languageMode(), QStringLiteral("en_US"));
    // 非法语言拒绝且不改变当前模式。
    QVERIFY(!m_i18n->setLanguage(QStringLiteral("fr_FR")));
    QCOMPARE(m_i18n->languageMode(), QStringLiteral("en_US"));

    // DConfig meta 就绪（ui/language 键可写）时验证“退出重开保持”（新实例读到 en_US）。
    if (m_config->available() && m_config->languageMode() == QLatin1String("en_US")) {
        AppConfig fresh;
        QCOMPARE(fresh.languageMode(), QStringLiteral("en_US"));
    } else {
        qWarning() << "[test_languagePersistence] DConfig ui/language not persisted in this"
                      " environment (system meta stale or backend unavailable); runtime switch verified";
    }

    // 切回中文再恢复原值，避免污染后续用例。
    QVERIFY(QMetaObject::invokeMethod(zhBtn, "clicked"));
    QTRY_COMPARE(m_i18n->languageMode(), QStringLiteral("zh_CN"));
    QVERIFY(m_i18n->setLanguage(originalMode));
    QTRY_COMPARE(m_i18n->languageMode(), originalMode);
    prefs->setProperty("visible", false);
    QTRY_VERIFY(!prefs->property("visible").toBool());
}

void TestQmlMatrix::test_preferencesSettings()
{
    // 记录原值，结束后恢复，避免污染其它用例/宿主配置。
    const QString origIsoDir = m_config->isoDirectory();
    const QStringList origScanDirs = m_config->isoScanDirs();
    const QString origPool = m_config->poolDefault();
    const bool origAutoOpen = m_config->autoOpenViewer();
    const bool origAutoResume = m_config->autoResumeSetup();
    const bool origDownload = m_config->downloadAccelerate();
    const QString origTheme = m_config->themeMode();
    const QString origStartup = m_config->startupBehavior();
    const QString origDownloadDir = m_config->downloadDir();
    QSettings origSettings;
    const bool hadScanMarker = origSettings.contains(QStringLiteral("iso/scanDirsInitialized"));
    const bool origScanMarker = origSettings.value(QStringLiteral("iso/scanDirsInitialized"), false).toBool();
    const bool hadLegacyDirs = origSettings.contains(QStringLiteral("iso/extraDirs"));
    const QStringList origLegacyDirs = origSettings.value(QStringLiteral("iso/extraDirs")).toStringList();

    QVERIFY(QMetaObject::invokeMethod(m_shell, "preferencesRequested"));
    QObject *prefs = obj(QStringLiteral("preferencesDialogHost"));
    QVERIFY(prefs != nullptr);
    QTRY_VERIFY(prefs->property("visible").toBool());

    // 五个分类均存在（无“后续阶段接入”占位页）。
    for (const char *key : {"general", "display", "iso", "storage", "about"})
        QVERIFY2(obj(QStringLiteral("prefCat_") + QString::fromLatin1(key)) != nullptr, key);

    // 常规：主题三档 + 启动行为 + 自动续装 → AppConfig 持久化。
    QTRY_VERIFY(obj(QStringLiteral("prefThemeSystem")) != nullptr);
    QVERIFY(obj(QStringLiteral("prefThemeLight")) != nullptr);
    QVERIFY(obj(QStringLiteral("prefThemeDark")) != nullptr);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("prefThemeDark")), "clicked"));
    QTRY_COMPARE(m_settings->themeMode(), QStringLiteral("dark"));
    QVERIFY(obj(QStringLiteral("prefThemeStatus"))->property("text").toString()
            .contains(QStringLiteral("已保存")));
    {
        AppConfig fresh;
        QCOMPARE(fresh.themeMode(), QStringLiteral("dark"));
    }
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("prefThemeSystem")), "clicked"));
    QTRY_COMPARE(m_settings->themeMode(), QStringLiteral("system"));

    QTRY_VERIFY(obj(QStringLiteral("prefStartupHome")) != nullptr);
    QVERIFY(obj(QStringLiteral("prefStartupRestore")) != nullptr);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("prefStartupRestore")), "clicked"));
    QTRY_COMPARE(m_settings->startupBehavior(), QStringLiteral("restore"));
    QVERIFY(obj(QStringLiteral("prefStartupStatus"))->property("text").toString()
            .contains(QStringLiteral("已保存")));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("prefStartupHome")), "clicked"));
    QTRY_COMPARE(m_settings->startupBehavior(), QStringLiteral("home"));

    QTRY_VERIFY(obj(QStringLiteral("prefAutoResumeSetup")) != nullptr);
    obj(QStringLiteral("prefAutoResumeSetup"))->setProperty("checked", false);
    QTRY_VERIFY(!m_settings->autoResumeSetup());
    {
        AppConfig fresh;
        if (fresh.available())
            QVERIFY(!fresh.autoResumeSetup());
    }

    // 显示：自动打开显示（2.0.0 已移除无消费者的标签页模式开关）。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("prefCat_display")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("prefAutoOpenViewer")) != nullptr);
    QVERIFY(obj(QStringLiteral("prefTabbedViewerMode")) == nullptr);
    obj(QStringLiteral("prefAutoOpenViewer"))->setProperty("checked", false);
    QTRY_VERIFY(!m_settings->autoOpenViewer());

    // ISO 库与下载：扫描目录列表 + 起始位置 + 下载目录（路径经 deepin 文件管理器选择，修改即时生效）。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("prefCat_iso")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("prefScanGroup")) != nullptr);
    QVERIFY(obj(QStringLiteral("prefScanSummary")) != nullptr);
    QVERIFY(obj(QStringLiteral("prefAddScanDir")) != nullptr);
    QVERIFY(obj(QStringLiteral("prefStartDirValue")) != nullptr);
    QVERIFY(obj(QStringLiteral("prefChangeStartDir")) != nullptr);
    QVERIFY(obj(QStringLiteral("prefResetStartDir")) != nullptr);
    QVERIFY(obj(QStringLiteral("prefDownloadDirValue")) != nullptr);
    QVERIFY(obj(QStringLiteral("prefChooseDownloadDir")) != nullptr);
    QVERIFY(obj(QStringLiteral("prefResetDownloadDir")) != nullptr);
    QVERIFY(obj(QStringLiteral("prefDownloadAccelerate")) != nullptr);
    QVERIFY(obj(QStringLiteral("prefToast")) != nullptr);
    // 旧版手输文本框 / 独立保存按钮已移除。
    QVERIFY(obj(QStringLiteral("prefIsoScanDirs")) == nullptr);
    QVERIFY(obj(QStringLiteral("prefSaveIsoDirs")) == nullptr);
    QVERIFY(obj(QStringLiteral("prefIsoDirectory")) == nullptr);

    // 设置确定目录：列表逐条呈现，且不再隐式合并旧版 iso/extraDirs。
    const QString scanA = QStringLiteral("/tmp/kvm-iso-a");
    const QString scanB = QStringLiteral("/tmp/kvm-iso-b");
    {
        QSettings settings;
        settings.setValue(QStringLiteral("iso/extraDirs"),
                          QStringList{QStringLiteral("/tmp/kvm-legacy-iso")});
        settings.sync();
    }
    QVERIFY(m_settings->applyIsoScanDirs(QStringList{scanA}));
    QTRY_VERIFY(obj(QStringLiteral("prefScanDirRow_0")) != nullptr);
    QCOMPARE(m_settings->isoScanDirs(), QStringList{scanA});
    QTRY_VERIFY(!QSettings().contains(QStringLiteral("iso/extraDirs")));

    // 添加扫描目录：先验证 deepin 文件管理器不可用时的失败回退（不启动真实对话框）。
    m_configCtl->setDirFileDialogServiceForTest(
        QStringLiteral("com.deepin.filemanager.filedialog.kvmtest.missing"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("prefAddScanDir")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("prefToast"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("prefToast"))->property("message").toString()
            .contains(QStringLiteral("deepin 文件管理器")));
    QCOMPARE(prefs->property("pendingDirPick").toString(), QString());
    m_configCtl->setDirFileDialogServiceForTest(QString());

    // 模拟系统目录选择返回：添加第二个目录 → 即时写入并 toast 反馈。
    prefs->setProperty("pendingDirPick", QStringLiteral("addScan"));
    m_configCtl->directoryDialogSelected(scanB);
    QTRY_COMPARE(m_settings->isoScanDirs(), QStringList({scanA, scanB}));
    QTRY_VERIFY(obj(QStringLiteral("prefScanDirRow_1")) != nullptr);
    QVERIFY(obj(QStringLiteral("prefToast"))->property("message").toString()
            .contains(QStringLiteral("已添加扫描目录")));

    // 重复目录被拒绝：列表保持不变并提示。
    prefs->setProperty("pendingDirPick", QStringLiteral("addScan"));
    m_configCtl->directoryDialogSelected(scanA);
    QCOMPARE(m_settings->isoScanDirs(), QStringList({scanA, scanB}));
    QVERIFY(obj(QStringLiteral("prefToast"))->property("message").toString()
            .contains(QStringLiteral("已在扫描列表")));

    // 更换第 2 项为临时 ISO 目录。
    prefs->setProperty("pendingDirPick", QStringLiteral("replaceScan"));
    prefs->setProperty("pendingReplaceIndex", 1);
    m_configCtl->directoryDialogSelected(m_isoDir.path());
    QTRY_COMPARE(m_settings->isoScanDirs(), QStringList({scanA, m_isoDir.path()}));

    // 点击行内「移除」：立即生效。
    QTRY_VERIFY(obj(QStringLiteral("prefScanDirRemove_0")) != nullptr);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("prefScanDirRemove_0")), "clicked"));
    QTRY_COMPARE(m_settings->isoScanDirs(), QStringList{m_isoDir.path()});
    QTRY_VERIFY(obj(QStringLiteral("prefScanDirRow_1")) == nullptr);
    QTRY_VERIFY(obj(QStringLiteral("prefScanDirRow_0")) != nullptr);

    // 取消目录选择不改变配置。
    prefs->setProperty("pendingDirPick", QStringLiteral("startDir"));
    m_configCtl->directoryDialogRejected();
    QCOMPARE(prefs->property("pendingDirPick").toString(), QString());

    // 移除全部 → 明确保存空列表（不会回退默认目录），显示空列表说明。
    QTRY_VERIFY(obj(QStringLiteral("prefScanDirRemove_0")) != nullptr);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("prefScanDirRemove_0")), "clicked"));
    QTRY_VERIFY(m_settings->isoScanDirs().isEmpty());
    QTRY_VERIFY(obj(QStringLiteral("prefScanDirsEmpty")) != nullptr
                && obj(QStringLiteral("prefScanDirsEmpty"))->property("visible").toBool());

    // 起始位置：目录选择回填 → 规范化保存；恢复默认清空。
    prefs->setProperty("pendingDirPick", QStringLiteral("startDir"));
    m_configCtl->directoryDialogSelected(QStringLiteral(" /tmp/kvm-iso-start/ "));
    QTRY_COMPARE(m_settings->isoDirectory(), QStringLiteral("/tmp/kvm-iso-start"));
    QTRY_VERIFY(obj(QStringLiteral("prefStartDirValue"))->property("text").toString()
                == QStringLiteral("/tmp/kvm-iso-start"));
    QTRY_VERIFY(obj(QStringLiteral("prefResetStartDir"))->property("enabled").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("prefResetStartDir")), "clicked"));
    QTRY_VERIFY(m_settings->isoDirectory().isEmpty());
    QTRY_VERIFY(obj(QStringLiteral("prefStartDirValue"))->property("text").toString()
                .contains(QStringLiteral("默认")));

    // 下载目录：选择回填 → 规范化保存；恢复默认清空。
    prefs->setProperty("pendingDirPick", QStringLiteral("downloadDir"));
    m_configCtl->directoryDialogSelected(QStringLiteral(" /tmp/kvm-dl/ "));
    QTRY_COMPARE(m_settings->downloadDir(), QStringLiteral("/tmp/kvm-dl"));
    QTRY_VERIFY(obj(QStringLiteral("prefDownloadDirValue"))->property("text").toString()
                == QStringLiteral("/tmp/kvm-dl"));
    QTRY_VERIFY(obj(QStringLiteral("prefResetDownloadDir"))->property("enabled").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("prefResetDownloadDir")), "clicked"));
    QTRY_VERIFY(m_settings->downloadDir().isEmpty());
    QTRY_VERIFY(obj(QStringLiteral("prefDownloadDirValue"))->property("text").toString()
                .contains(QStringLiteral("未设置")));

    obj(QStringLiteral("prefDownloadAccelerate"))->setProperty("checked", true);
    QTRY_VERIFY(m_settings->downloadAccelerate());
    obj(QStringLiteral("prefDownloadAccelerate"))->setProperty("checked", false);
    QTRY_VERIFY(!m_settings->downloadAccelerate());

    // 存储：默认存储池保存。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("prefCat_storage")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("prefPoolDefault")) != nullptr);
    obj(QStringLiteral("prefPoolDefault"))->setProperty("text", QStringLiteral("  pool-x "));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("prefSavePoolDefault")), "clicked"));
    QTRY_COMPARE(m_settings->poolDefault(), QStringLiteral("pool-x"));
    QVERIFY(obj(QStringLiteral("prefStorageStatus"))->property("text").toString()
            .contains(QStringLiteral("已保存")));

    // 关于：版本/许可/主页。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("prefCat_about")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("prefAboutVersion")) != nullptr);
    QVERIFY(obj(QStringLiteral("prefAboutVersion"))->property("text").toString()
            .contains(QStringLiteral(APP_VERSION)));
    QCOMPARE(obj(QStringLiteral("prefAboutLicense"))->property("text").toString(),
             QStringLiteral("GPL-3.0-or-later"));
    QVERIFY(obj(QStringLiteral("prefAboutHomepage"))->property("text").toString()
            .contains(QStringLiteral("github.com")));

    // 恢复原值并关闭。
    m_settings->setIsoDirectory(origIsoDir);
    m_settings->setIsoScanDirs(origScanDirs);
    {
        QSettings settings;
        if (hadScanMarker)
            settings.setValue(QStringLiteral("iso/scanDirsInitialized"), origScanMarker);
        else
            settings.remove(QStringLiteral("iso/scanDirsInitialized"));
        if (hadLegacyDirs)
            settings.setValue(QStringLiteral("iso/extraDirs"), origLegacyDirs);
        else
            settings.remove(QStringLiteral("iso/extraDirs"));
        settings.sync();
    }
    m_settings->setPoolDefault(origPool);
    m_settings->setAutoOpenViewer(origAutoOpen);
    m_settings->setAutoResumeSetup(origAutoResume);
    m_settings->setDownloadAccelerate(origDownload);
    m_settings->setThemeMode(origTheme);
    m_settings->setStartupBehavior(origStartup);
    m_settings->setDownloadDir(origDownloadDir);
    prefs->setProperty("visible", false);
    QTRY_VERIFY(!prefs->property("visible").toBool());
}

void TestQmlMatrix::test_displayBackendSettings()
{
    const QString origBackend = m_config->consoleBackend();
    const QString origViewer = m_config->viewerProgram();

    QVERIFY(QMetaObject::invokeMethod(m_shell, "preferencesRequested"));
    QObject *prefs = obj(QStringLiteral("preferencesDialogHost"));
    QVERIFY(prefs != nullptr);
    QTRY_VERIFY(prefs->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("prefCat_display")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("prefBackendExternal")) != nullptr);
    QVERIFY(obj(QStringLiteral("prefBackendBuiltin")) != nullptr);

    // 切换显示后端为外部 virt-viewer：持久化到 AppConfig（旧 meta 下回退 QSettings 亦生效）。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("prefBackendExternal")), "clicked"));
    QTRY_COMPARE(m_settings->consoleBackend(), QStringLiteral("external"));
    QVERIFY(obj(QStringLiteral("prefBackendStatus"))->property("text").toString()
            .contains(QStringLiteral("已保存")));
    {
        AppConfig fresh;
        QCOMPARE(fresh.consoleBackend(), QStringLiteral("external"));
    }
    // ConsoleController 订阅配置变更并通知 QML（backend 由 CONSTANT 改为可通知属性）。
    ConsoleController localCtl(m_libvirt, m_config, m_shell, this);
    QCOMPARE(localCtl.backend(), QStringLiteral("external"));
    QSignalSpy backendSpy(&localCtl, &ConsoleController::backendChanged);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("prefBackendBuiltin")), "clicked"));
    QTRY_COMPARE(m_settings->consoleBackend(), QStringLiteral("builtin"));
    QTRY_VERIFY(backendSpy.count() >= 1);

    // 外部查看器路径：保存并回读（留空表示从 PATH 查找）。
    obj(QStringLiteral("prefViewerProgram"))->setProperty("text", QStringLiteral(" /usr/bin/virt-viewer "));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("prefSaveViewerProgram")), "clicked"));
    QTRY_COMPARE(m_settings->viewerProgram(), QStringLiteral("/usr/bin/virt-viewer"));
    {
        AppConfig fresh;
        QCOMPARE(fresh.viewerProgram(), QStringLiteral("/usr/bin/virt-viewer"));
    }

    // 还原原值并关闭首选项。
    m_settings->setConsoleBackend(origBackend);
    m_settings->setViewerProgram(origViewer);
    prefs->setProperty("visible", false);
    QTRY_VERIFY(!prefs->property("visible").toBool());
}

void TestQmlMatrix::test_vmTabSummary()
{
    // 清理此前用例遗留的标签（如向导创建的 vm:qml-vm），只保留常驻主页。
    {
        const QVariantList tabs = m_shell->tabs();
        for (const QVariant &t : tabs) {
            const QString id = t.toMap().value(QStringLiteral("tabId")).toString();
            if (id != QLatin1String("home"))
                m_shell->closeTab(id);
        }
    }
    QTRY_COMPARE(m_shell->tabs().size(), 1);

    // 运行中 VM + 域详情（磁盘 virtio 60GiB / QXL / BIOS / 1 快照 / NAT 网卡）。
    // 客户机系统名由向导创建时持久化（vmMeta/osName/<domain>），此处模拟已记录。
    {
        QSettings settings;
        settings.setValue(QStringLiteral("vmMeta/osName/ubuntu"), QStringLiteral("Ubuntu 24.04"));
    }
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
    m_libvirt->domainDetailReady(QStringLiteral("ubuntu"),
                                 makeQmlDetail(QStringLiteral("ubuntu"), vmstate::PowerState::Running));
    QCoreApplication::processEvents();
    // 元数据角色：osName（持久化）+ network/location（域详情）；磁盘文件不存在时 lastModified 为占位。
    const QVariantMap metaInfo = m_vm->info(QStringLiteral("ubuntu"));
    QCOMPARE(metaInfo.value(QStringLiteral("osName")).toString(), QStringLiteral("Ubuntu 24.04"));
    QCOMPARE(metaInfo.value(QStringLiteral("network")).toString(), QStringLiteral("default"));
    QCOMPARE(metaInfo.value(QStringLiteral("location")).toString(),
             QStringLiteral("/var/lib/libvirt/images"));
    m_shell->selectDomain(QStringLiteral("ubuntu"));
    m_shell->openVmTab(QStringLiteral("ubuntu"));
    QTRY_VERIFY(obj(QStringLiteral("vmTabView")) != nullptr);
    QTRY_COMPARE(obj(QStringLiteral("vmTabView"))->property("stateKey").toString(),
                 QStringLiteral("running"));

    // 摘要 8 项：磁盘/显示/固件/最近快照/网络来自域详情缓存；客户机系统来自元数据。
    QCOMPARE(obj(QStringLiteral("vmSummaryValue_os"))->property("text").toString(),
             QStringLiteral("Ubuntu 24.04"));
    QCOMPARE(obj(QStringLiteral("vmSummaryValue_memory"))->property("text").toString(),
             QStringLiteral("4 GiB"));
    QCOMPARE(obj(QStringLiteral("vmSummaryValue_disk"))->property("text").toString(),
             QStringLiteral("VIRTIO · 60 GiB"));
    QCOMPARE(obj(QStringLiteral("vmSummaryValue_network"))->property("text").toString(),
             QStringLiteral("NAT"));
    QCOMPARE(obj(QStringLiteral("vmSummaryValue_display"))->property("text").toString(),
             QStringLiteral("QXL"));
    QCOMPARE(obj(QStringLiteral("vmSummaryValue_firmware"))->property("text").toString(),
             QStringLiteral("BIOS"));
    QCOMPARE(obj(QStringLiteral("vmSummaryValue_snapshot"))->property("text").toString(),
             QStringLiteral("1 个快照"));

    // 运行态主按钮为「关机」，点击下发 shutdown（不再显示错误的「启动」）。
    QSignalSpy powerSpy(m_shell, &ShellState::powerActionInvoked);
    QObject *primary = obj(QStringLiteral("vmTabPrimaryAction"));
    QVERIFY(primary != nullptr);
    QCOMPARE(primary->property("text").toString(), QStringLiteral("关机"));
    QCOMPARE(obj(QStringLiteral("vmTabStatusText"))->property("text").toString(),
             QStringLiteral("虚拟机运行中"));
    QVERIFY(QMetaObject::invokeMethod(primary, "clicked"));
    QTRY_COMPARE(powerSpy.count(), 1);
    QCOMPARE(powerSpy.last().at(0).toString(), QStringLiteral("shutdown"));
    QCOMPARE(powerSpy.last().at(1).toString(), QStringLiteral("ubuntu"));

    // 已暂停：主按钮「继续」→ resume。
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Paused, 2, 4096)});
    QTRY_COMPARE(m_shell->activeVmPowerState(), QStringLiteral("paused"));
    QTRY_COMPARE(primary->property("text").toString(), QStringLiteral("继续"));
    QVERIFY(QMetaObject::invokeMethod(primary, "clicked"));
    QTRY_COMPARE(powerSpy.count(), 2);
    QCOMPARE(powerSpy.last().at(0).toString(), QStringLiteral("resume"));
    QCOMPARE(obj(QStringLiteral("vmTabStatusText"))->property("text").toString(),
             QStringLiteral("虚拟机已暂停"));

    // 已关机：主按钮「启动」→ start；摘要仍来自详情缓存。
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Shutoff, 2, 4096)});
    QTRY_COMPARE(m_shell->activeVmPowerState(), QStringLiteral("shutoff"));
    QTRY_COMPARE(primary->property("text").toString(), QStringLiteral("启动"));
    QVERIFY(QMetaObject::invokeMethod(primary, "clicked"));
    QTRY_COMPARE(powerSpy.count(), 3);
    QCOMPARE(powerSpy.last().at(0).toString(), QStringLiteral("start"));
    QCOMPARE(obj(QStringLiteral("vmTabStatusText"))->property("text").toString(),
             QStringLiteral("虚拟机未运行"));
    QCOMPARE(obj(QStringLiteral("vmSummaryValue_disk"))->property("text").toString(),
             QStringLiteral("VIRTIO · 60 GiB"));
    m_shell->closeTab(QStringLiteral("vm:ubuntu"));
    QTRY_COMPARE(m_shell->tabs().size(), 1);

    // 无详情缓存的 VM：磁盘/显示/固件/最近快照显示占位 "—"，主按钮「启动」。
    feedSnapshot({makeDomain(QStringLiteral("fresh-vm"), vmstate::PowerState::Shutoff, 1, 1024)});
    m_shell->selectDomain(QStringLiteral("fresh-vm"));
    m_shell->openVmTab(QStringLiteral("fresh-vm"));
    QTRY_VERIFY(obj(QStringLiteral("vmTabView")) != nullptr);
    QTRY_COMPARE(obj(QStringLiteral("vmTabView"))->property("domain").toString(),
                 QStringLiteral("fresh-vm"));
    QCOMPARE(obj(QStringLiteral("vmSummaryValue_disk"))->property("text").toString(), QStringLiteral("—"));
    QCOMPARE(obj(QStringLiteral("vmSummaryValue_display"))->property("text").toString(), QStringLiteral("—"));
    QCOMPARE(obj(QStringLiteral("vmSummaryValue_firmware"))->property("text").toString(), QStringLiteral("—"));
    QCOMPARE(obj(QStringLiteral("vmSummaryValue_snapshot"))->property("text").toString(), QStringLiteral("—"));
    QCOMPARE(obj(QStringLiteral("vmTabPrimaryAction"))->property("text").toString(), QStringLiteral("启动"));
    m_shell->closeTab(QStringLiteral("vm:fresh-vm"));
    QTRY_COMPARE(m_shell->tabs().size(), 1);

    // 清理持久化的客户机系统名并还原标准 VM 列表，避免影响后续用例。
    {
        QSettings settings;
        settings.remove(QStringLiteral("vmMeta/osName/ubuntu"));
    }
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
}

void TestQmlMatrix::test_toolbarSnapshotAndEnvChip()
{
    auto *win = qobject_cast<QQuickWindow *>(m_root);
    QVERIFY(win != nullptr);
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
    m_shell->selectDomain(QStringLiteral("ubuntu"));
    m_shell->activateTab(QStringLiteral("home"));
    QTRY_VERIFY(obj(QStringLiteral("homeView")) != nullptr);

    // 环境 chip 真实鼠标点击 → 打开环境管家工具标签（先于弹层操作，避免 Popup 遮挡）。
    win->show();
    QVERIFY(QTest::qWaitForWindowExposed(win));
    win->requestActivate();
    QTest::qWait(200);
    // 关闭此前用例可能遗留的弹层/浮层，避免首个点击被 CloseOnPressOutside 吞掉。
    QTest::keyClick(win, Qt::Key_Escape);
    QTest::qWait(50);
    QObject *chip = obj(QStringLiteral("envChip"));
    auto *chipItem = qobject_cast<QQuickItem *>(chip);
    QVERIFY(chipItem != nullptr);
    const QPoint chipPos = chipItem->mapToScene(QPointF(chipItem->width() / 2.0,
                                                         chipItem->height() / 2.0)).toPoint();
    QVERIFY2(chipPos.x() > 0 && chipPos.y() > 0
             && chipPos.x() < win->width() && chipPos.y() < win->height(),
             qPrintable(QStringLiteral("envChip scene pos out of window: %1,%2 window %3x%4")
                        .arg(chipPos.x()).arg(chipPos.y()).arg(win->width()).arg(win->height())));
    QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, chipPos);
    QTRY_COMPARE(m_shell->currentTab(), QStringLiteral("tool:env"));
    QTRY_VERIFY(obj(QStringLiteral("envManagerView")) != nullptr);
    m_shell->closeTab(QStringLiteral("tool:env"));
    QTRY_COMPARE(m_shell->tabs().size(), 1);
    m_shell->activateTab(QStringLiteral("home"));
    QTRY_VERIFY(obj(QStringLiteral("homeView")) != nullptr);

    // 快照 ▾ 下拉：选中 VM 时可用；含拍摄快照/快照管理器两项。
    QObject *snapBtn = obj(QStringLiteral("toolSnapshot"));
    QVERIFY(snapBtn != nullptr);
    QTRY_VERIFY(snapBtn->property("enabled").toBool());
    QVERIFY(QMetaObject::invokeMethod(snapBtn, "clicked"));
    QObject *snapMenu = obj(QStringLiteral("toolSnapshotMenu"));
    QVERIFY(snapMenu != nullptr);
    QTRY_VERIFY(snapMenu->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("toolSnapshotCreate")) != nullptr);
    QVERIFY(obj(QStringLiteral("toolSnapshotManager")) != nullptr);
    snapMenu->setProperty("visible", false);
    QTRY_VERIFY(!snapMenu->property("visible").toBool());

    // 拍摄快照… → 打开快照管理器并直接展开拍摄表单。
    QSignalSpy createSpy(m_shell, &ShellState::snapshotCreateRequested);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("mainToolBar")), "dispatchSnapshot",
                                      Q_ARG(QVariant, QStringLiteral("create"))));
    QTRY_COMPARE(createSpy.count(), 1);
    QObject *manager = obj(QStringLiteral("snapshotManagerHost"));
    QVERIFY(manager != nullptr);
    QTRY_VERIFY(manager->property("visible").toBool());
    QTRY_VERIFY(obj(QStringLiteral("snapshotCreatePane")) != nullptr
                && obj(QStringLiteral("snapshotCreatePane"))->property("visible").toBool());
    manager->setProperty("visible", false);
    QTRY_VERIFY(!manager->property("visible").toBool());

    // 快照管理器… → 打开快照管理器（不展开拍摄表单）。
    QSignalSpy mgrSpy(m_shell, &ShellState::snapshotRequested);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("mainToolBar")), "dispatchSnapshot",
                                      Q_ARG(QVariant, QStringLiteral("manager"))));
    QTRY_COMPARE(mgrSpy.count(), 1);
    QTRY_VERIFY(manager->property("visible").toBool());
    QTRY_VERIFY(!obj(QStringLiteral("snapshotCreatePane"))->property("visible").toBool());
    manager->setProperty("visible", false);
    QTRY_VERIFY(!manager->property("visible").toBool());
}

void TestQmlMatrix::test_toolsAndAdvancedOptions()
{
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
    m_shell->selectDomain(QStringLiteral("ubuntu"));
    m_shell->activateTab(QStringLiteral("home"));
    QVERIFY(QMetaObject::invokeMethod(m_shell, "configRequested"));
    QObject *configDlg = obj(QStringLiteral("configDialogHost"));
    QVERIFY(configDlg != nullptr);
    QTRY_VERIFY(configDlg->property("visible").toBool());
    QTRY_VERIFY(obj(QStringLiteral("configTabOptions")) != nullptr);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configTabOptions")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("configNav_tools")) != nullptr);

    // 客户机工具页：未缓存状态 → 安装/检测提示；Linux 发行版切换命令与复制。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configNav_tools")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("toolsSectionScroll")) != nullptr
                && obj(QStringLiteral("toolsSectionScroll"))->property("visible").toBool());
    QTRY_VERIFY(obj(QStringLiteral("toolsStatusBadge")) != nullptr);
    QCOMPARE(obj(QStringLiteral("toolsStatusBadge"))->property("customText").toString(),
             QStringLiteral("未缓存"));
    QVERIFY(obj(QStringLiteral("toolsLinuxCommand"))->property("text").toString()
            .contains(QStringLiteral("spice-vdagent")));
    QVERIFY(obj(QStringLiteral("toolsLinuxCommand"))->property("text").toString()
            .contains(QStringLiteral("apt-get")));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("toolsLinuxDistro_1")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("toolsLinuxCommand"))->property("text").toString()
                .contains(QStringLiteral("dnf")));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("toolsLinuxDistro_2")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("toolsLinuxCommand"))->property("text").toString()
                .contains(QStringLiteral("pacman")));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("toolsLinuxDistro_0")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("toolsLinuxCommand"))->property("text").toString()
                .contains(QStringLiteral("apt-get")));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("toolsInstallButton")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("toolsHintText"))->property("text").toString()
                .contains(QStringLiteral("尚未下载")));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("toolsCheckButton")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("toolsHintText"))->property("text").toString()
                .contains(QStringLiteral("未找到")));
    // Windows 工具盘下载/检查更新入口（未缓存时检查更新只提示，不发网络请求）。
    QVERIFY(obj(QStringLiteral("toolsDownloadButton")) != nullptr);
    QVERIFY(obj(QStringLiteral("toolsUpdateButton")) != nullptr);
    QVERIFY(obj(QStringLiteral("toolsProgressBox")) != nullptr);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("toolsUpdateButton")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("toolsHintText"))->property("text").toString()
                .contains(QStringLiteral("尚未下载")));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("toolsCopyLinuxButton")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("toolsHintText"))->property("text").toString()
                .contains(QStringLiteral("剪贴板")));

    // 缓存工具盘存在时：状态变为已缓存，可挂载到当前 VM 光驱。
    const QString cacheDir = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
                                 .filePath(QStringLiteral("guest-tools"));
    QVERIFY(QDir().mkpath(cacheDir));
    const QString isoPath = QDir(cacheDir).filePath(QStringLiteral("spice-guest-tools.iso"));
    {
        QFile iso(isoPath);
        QVERIFY(iso.open(QIODevice::WriteOnly));
        iso.write(QByteArray(2 * 1024 * 1024, 'x'));
        iso.close();
    }
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("toolsCheckButton")), "clicked"));
    QTRY_COMPARE(obj(QStringLiteral("toolsStatusBadge"))->property("customText").toString(),
                 QStringLiteral("工具盘已缓存"));
    QVERIFY(obj(QStringLiteral("toolsVersionText"))->property("text").toString()
            .contains(QStringLiteral("MiB")));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("toolsInstallButton")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("toolsHintText"))->property("text").toString()
                .contains(QStringLiteral("挂载")));
    QFile::remove(isoPath);

    // 高级页：查看日志按钮 → Shell.requestVmAction("log", domain) 并打开日志对话框。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configNav_advanced")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("advancedSectionScroll")) != nullptr
                && obj(QStringLiteral("advancedSectionScroll"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("openLogButton")) != nullptr);
    QSignalSpy actionSpy(m_shell, &ShellState::vmActionRequested);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("openLogButton")), "clicked"));
    QTRY_COMPARE(actionSpy.count(), 1);
    QCOMPARE(actionSpy.at(0).at(0).toString(), QStringLiteral("log"));
    QCOMPARE(actionSpy.at(0).at(1).toString(), QStringLiteral("ubuntu"));
    QObject *logDlg = obj(QStringLiteral("vmLogDialogHost"));
    QTRY_VERIFY(logDlg != nullptr && logDlg->property("visible").toBool());
    logDlg->setProperty("visible", false);
    QTRY_VERIFY(!logDlg->property("visible").toBool());

    configDlg->setProperty("visible", false);
    QTRY_VERIFY(!configDlg->property("visible").toBool());
}

void TestQmlMatrix::test_autoOpenViewerConsumer()
{
    // autoOpenViewer：创建成功后自动打开 VM 标签；关闭时只选中不自动开标签。
    const bool orig = m_config->autoOpenViewer();
    m_vm->setConfig(m_config);
    m_wizardCtl->setConfig(m_config);
    m_config->setAutoOpenViewer(false);
    m_libvirt->domainCreated(true, QString(), QStringLiteral("autoopen-vm"));
    QCoreApplication::processEvents();
    QVERIFY(!obj(QStringLiteral("tab_vm:autoopen-vm")));
    m_shell->selectDomain(QString());

    m_config->setAutoOpenViewer(true);
    m_libvirt->domainCreated(true, QString(), QStringLiteral("autoopen-vm"));
    QTRY_VERIFY(obj(QStringLiteral("tab_vm:autoopen-vm")) != nullptr);
    m_shell->closeTab(QStringLiteral("vm:autoopen-vm"));
    m_config->setAutoOpenViewer(orig);
    m_vm->setConfig(nullptr);
    m_wizardCtl->setConfig(nullptr);
}

void TestQmlMatrix::test_menuCompleteness()
{
    // 清理标签并准备两台 VM（ubuntu 运行中，便于退出确认与电源项）。
    {
        const QVariantList tabs = m_shell->tabs();
        for (const QVariant &t : tabs) {
            const QString id = t.toMap().value(QStringLiteral("tabId")).toString();
            if (id != QLatin1String("home"))
                m_shell->closeTab(id);
        }
    }
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
    QCoreApplication::processEvents();
    QObject *menuBar = obj(QStringLiteral("menuBar"));
    QVERIFY(menuBar != nullptr);
    auto *win = qobject_cast<QQuickWindow *>(m_root);
    QVERIFY(win != nullptr);

    // 1) 五菜单项集合对齐【分配】§2.1。
    const QVariantList menus = menuBar->property("menus").toList();
    auto idsOf = [&menus](const QString &key) -> QStringList {
        for (const QVariant &m : menus) {
            const QVariantMap map = m.toMap();
            if (map.value(QStringLiteral("key")).toString() != key)
                continue;
            QStringList ids;
            for (const QVariant &it : map.value(QStringLiteral("items")).toList())
                ids << it.toMap().value(QStringLiteral("id")).toString();
            return ids;
        }
        return {};
    };
    auto labelOf = [&menus](const QString &key, const QString &id) -> QString {
        for (const QVariant &m : menus) {
            const QVariantMap map = m.toMap();
            if (map.value(QStringLiteral("key")).toString() != key)
                continue;
            for (const QVariant &it : map.value(QStringLiteral("items")).toList()) {
                const QVariantMap item = it.toMap();
                if (item.value(QStringLiteral("id")).toString() == id)
                    return item.value(QStringLiteral("label")).toString();
            }
        }
        return {};
    };
    for (const char *id : {"newVm", "import", "newFolder", "importIso", "quit"})
        QVERIFY2(idsOf(QStringLiteral("file")).contains(QString::fromLatin1(id)), id);
    for (const char *id : {"preferences", "settings", "rename", "note"})
        QVERIFY2(idsOf(QStringLiteral("edit")).contains(QString::fromLatin1(id)), id);
    for (const char *id : {"toggleLibrary", "viewHome", "viewEnv", "viewIso", "viewStorage",
                           "fitWindow", "fullscreen", "refresh"})
        QVERIFY2(idsOf(QStringLiteral("view")).contains(QString::fromLatin1(id)), id);
    for (const char *id : {"start", "shutdownMenu", "reboot", "pause", "savestate",
                           "restorestate", "abortstate", "snapshotMenu", "media", "sendKeyMenu",
                           "clone", "export", "openConsole", "builtinConsole", "openExternal", "delete"})
        QVERIFY2(idsOf(QStringLiteral("vm")).contains(QString::fromLatin1(id)), id);
    for (const char *id : {"helpEnv", "helpDocs", "about"})
        QVERIFY2(idsOf(QStringLiteral("help")).contains(QString::fromLatin1(id)), id);
    QVERIFY(labelOf(QStringLiteral("file"), QStringLiteral("newVm")).contains(QStringLiteral("Ctrl+N")));
    QVERIFY(labelOf(QStringLiteral("file"), QStringLiteral("quit")).contains(QStringLiteral("Ctrl+Q")));
    QVERIFY(labelOf(QStringLiteral("view"), QStringLiteral("refresh")).contains(QStringLiteral("F5")));
    QVERIFY(labelOf(QStringLiteral("view"), QStringLiteral("fullscreen")).contains(QStringLiteral("Ctrl+Alt+Enter")));

    // 2) 无选中 VM：需选中的菜单动作被拦截。
    m_shell->selectDomain(QString());
    QCoreApplication::processEvents();
    QSignalSpy configSpy(m_shell, &ShellState::configRequested);
    QSignalSpy vmActionSpy(m_shell, &ShellState::vmActionRequested);
    QVERIFY(QMetaObject::invokeMethod(menuBar, "dispatch", Q_ARG(QVariant, QStringLiteral("settings"))));
    QVERIFY(QMetaObject::invokeMethod(menuBar, "dispatch", Q_ARG(QVariant, QStringLiteral("rename"))));
    QCOMPARE(configSpy.count(), 0);
    QCOMPARE(vmActionSpy.count(), 0);

    // 3) 选中 ubuntu：编辑/虚拟机菜单动作可达。
    m_shell->selectDomain(QStringLiteral("ubuntu"));
    QCoreApplication::processEvents();
    QVERIFY(QMetaObject::invokeMethod(menuBar, "dispatch", Q_ARG(QVariant, QStringLiteral("settings"))));
    QTRY_COMPARE(configSpy.count(), 1);
    QObject *configDlg = obj(QStringLiteral("configDialogHost"));
    QTRY_VERIFY(configDlg->property("visible").toBool());
    configDlg->setProperty("visible", false);
    QTRY_VERIFY(!configDlg->property("visible").toBool());

    QObject *actionDlg = obj(QStringLiteral("vmActionDialogHost"));
    QVERIFY(actionDlg != nullptr);
    for (const char *act : {"rename", "note", "clone", "export", "delete"}) {
        QVERIFY(QMetaObject::invokeMethod(menuBar, "dispatch",
                                          Q_ARG(QVariant, QString::fromLatin1(act))));
        QTRY_VERIFY(actionDlg->property("visible").toBool());
        QCOMPARE(actionDlg->property("action").toString(), QString::fromLatin1(act));
        actionDlg->setProperty("visible", false);
        QTRY_VERIFY(!actionDlg->property("visible").toBool());
    }

    // 4) 新建文件夹（含重名拒绝）。
    const QString folderName = QStringLiteral("menu-folder-%1").arg(QDateTime::currentMSecsSinceEpoch());
    QVERIFY(QMetaObject::invokeMethod(menuBar, "dispatch", Q_ARG(QVariant, QStringLiteral("newFolder"))));
    QTRY_VERIFY(actionDlg->property("visible").toBool());
    QCOMPARE(actionDlg->property("action").toString(), QStringLiteral("newFolder"));
    QTRY_VERIFY(obj(QStringLiteral("vmActionFolderName")) != nullptr);
    obj(QStringLiteral("vmActionFolderName"))->setProperty("text", folderName);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("vmActionConfirm")), "clicked"));
    QTRY_VERIFY(!actionDlg->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(menuBar, "dispatch", Q_ARG(QVariant, QStringLiteral("newFolder"))));
    QTRY_VERIFY(actionDlg->property("visible").toBool());
    obj(QStringLiteral("vmActionFolderName"))->setProperty("text", folderName);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("vmActionConfirm")), "clicked"));
    QTRY_VERIFY(!obj(QStringLiteral("vmActionError"))->property("text").toString().isEmpty());
    QVERIFY(actionDlg->property("visible").toBool());
    actionDlg->setProperty("visible", false);
    QTRY_VERIFY(!actionDlg->property("visible").toBool());

    // 5) 导入 ISO…：切到 ISO 库标签并打开导入对话框。
    QVERIFY(QMetaObject::invokeMethod(menuBar, "dispatch", Q_ARG(QVariant, QStringLiteral("importIso"))));
    QTRY_COMPARE(m_shell->currentTab(), QStringLiteral("tool:iso"));
    QObject *isoImport = obj(QStringLiteral("isoImportDialog"));
    QTRY_VERIFY(isoImport != nullptr && isoImport->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("isoImportCancel")), "clicked"));
    QTRY_VERIFY(!isoImport->property("visible").toBool());
    m_shell->closeTab(QStringLiteral("tool:iso"));
    m_shell->activateTab(QStringLiteral("home"));
    QTRY_VERIFY(obj(QStringLiteral("homeView")) != nullptr);

    // 6) 更换 ISO…（主窗口公共弹层）与发送 CAD。
    QVERIFY(QMetaObject::invokeMethod(menuBar, "dispatch", Q_ARG(QVariant, QStringLiteral("media"))));
    QObject *picker = obj(QStringLiteral("mainMediaPicker"));
    QTRY_VERIFY(picker != nullptr && picker->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("mainmediaPickerCancel")), "clicked"));
    QTRY_VERIFY(!picker->property("visible").toBool());

    QSignalSpy powerSpy(m_shell, &ShellState::powerActionInvoked);
    QVERIFY(QMetaObject::invokeMethod(menuBar, "dispatch", Q_ARG(QVariant, QStringLiteral("cad"))));
    QTRY_COMPARE(powerSpy.count(), 1);
    QCOMPARE(powerSpy.last().at(0).toString(), QStringLiteral("ctrlAltdel"));

    // 7) 放弃保存状态：默认二次确认，取消不执行。
    QVERIFY(QMetaObject::invokeMethod(menuBar, "dispatch", Q_ARG(QVariant, QStringLiteral("abortstate"))));
    QObject *confirmDlg = obj(QStringLiteral("globalConfirmDialog"));
    QTRY_VERIFY(confirmDlg->property("visible").toBool());
    QCOMPARE(confirmDlg->property("pendingActionId").toString(), QStringLiteral("abortstate"));
    QObject *confirmCancel = confirmDlg->findChild<QObject *>(QStringLiteral("confirmCancel"));
    QVERIFY(confirmCancel != nullptr);
    QVERIFY(QMetaObject::invokeMethod(confirmCancel, "clicked"));
    QTRY_VERIFY(!confirmDlg->property("visible").toBool());
    QCOMPARE(powerSpy.count(), 1);

    // 8) 打开控制台 / 环境管家 / 快照▸ 子菜单。
    QVERIFY(QMetaObject::invokeMethod(menuBar, "dispatch", Q_ARG(QVariant, QStringLiteral("openConsole"))));
    QTRY_COMPARE(m_shell->currentTab(), QStringLiteral("vm:ubuntu"));
    m_shell->closeTab(QStringLiteral("vm:ubuntu"));
    m_shell->activateTab(QStringLiteral("home"));
    QTRY_VERIFY(obj(QStringLiteral("homeView")) != nullptr);

    QVERIFY(QMetaObject::invokeMethod(menuBar, "dispatch", Q_ARG(QVariant, QStringLiteral("helpEnv"))));
    QTRY_COMPARE(m_shell->currentTab(), QStringLiteral("tool:env"));
    m_shell->closeTab(QStringLiteral("tool:env"));
    m_shell->activateTab(QStringLiteral("home"));
    QTRY_VERIFY(obj(QStringLiteral("homeView")) != nullptr);

    // 快照▸：先点击顶级“虚拟机”按钮设置锚点，再展开子菜单并触发“拍摄快照…”。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("menu_vm")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("menuPopup"))->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(menuBar, "dispatch", Q_ARG(QVariant, QStringLiteral("snapshotMenu"))));
    QObject *snapSub = obj(QStringLiteral("snapshotSubMenu"));
    QVERIFY(snapSub != nullptr);
    QTRY_VERIFY(snapSub->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("snapshotSubCreate")) != nullptr);
    QVERIFY(obj(QStringLiteral("snapshotSubManager")) != nullptr);
    QSignalSpy createSpy(m_shell, &ShellState::snapshotCreateRequested);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("snapshotSubCreate")), "triggered"));
    QTRY_COMPARE(createSpy.count(), 1);
    QObject *manager = obj(QStringLiteral("snapshotManagerHost"));
    QTRY_VERIFY(manager != nullptr && manager->property("visible").toBool());
    manager->setProperty("visible", false);
    QTRY_VERIFY(!manager->property("visible").toBool());
    snapSub->setProperty("visible", false);
    obj(QStringLiteral("menuPopup"))->setProperty("visible", false);

    // 9) 文件 › 退出（有运行中 VM → 确认框，取消不退出）。
    QVERIFY(QMetaObject::invokeMethod(menuBar, "dispatch", Q_ARG(QVariant, QStringLiteral("quit"))));
    QObject *closeDlg = obj(QStringLiteral("closeVmConfirmDialog"));
    QVERIFY(closeDlg != nullptr);
    QTRY_VERIFY(closeDlg->property("visible").toBool());
    QVERIFY(closeDlg->property("message").toString().contains(QStringLiteral("ubuntu")));
    QObject *closeCancel = closeDlg->findChild<QObject *>(QStringLiteral("confirmCancel"));
    QVERIFY(closeCancel != nullptr);
    QVERIFY(QMetaObject::invokeMethod(closeCancel, "clicked"));
    QTRY_VERIFY(!closeDlg->property("visible").toBool());

    m_shell->selectDomain(QString());
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
}

void TestQmlMatrix::test_tabContextMenuFullscreenClose()
{
    {
        const QVariantList tabs = m_shell->tabs();
        for (const QVariant &t : tabs) {
            const QString id = t.toMap().value(QStringLiteral("tabId")).toString();
            if (id != QLatin1String("home"))
                m_shell->closeTab(id);
        }
    }
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
    m_shell->selectDomain(QStringLiteral("ubuntu"));
    m_shell->openVmTab(QStringLiteral("ubuntu"));
    m_shell->openToolTab(QStringLiteral("iso"));
    QTRY_COMPARE(m_shell->tabs().size(), 3);

    auto *win = qobject_cast<QQuickWindow *>(m_root);
    QVERIFY(win != nullptr);
    win->show();
    QVERIFY(QTest::qWaitForWindowExposed(win));
    QTest::qWait(150);
    QTest::keyClick(win, Qt::Key_Escape);
    QTest::qWait(50);

    // 1) 真实右键标签 → 上下文菜单。
    auto *vmTabItem = qobject_cast<QQuickItem *>(obj(QStringLiteral("tab_vm:ubuntu")));
    QVERIFY(vmTabItem != nullptr);
    QTest::mouseClick(win, Qt::RightButton, Qt::NoModifier,
                      vmTabItem->mapToScene(QPointF(vmTabItem->width() / 2.0,
                                                    vmTabItem->height() / 2.0)).toPoint());
    QObject *tabMenu = obj(QStringLiteral("tabContextMenu"));
    QVERIFY(tabMenu != nullptr);
    QTRY_VERIFY(tabMenu->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("tabMenuClose")) != nullptr);
    QVERIFY(obj(QStringLiteral("tabMenuCloseOthers")) != nullptr);
    QVERIFY(obj(QStringLiteral("tabMenuCloseAll")) != nullptr);
    QVERIFY(obj(QStringLiteral("tabMenuLocate")) != nullptr);
    tabMenu->setProperty("visible", false);
    QTRY_VERIFY(!tabMenu->property("visible").toBool());

    // 2) 在库中定位：显示库并选中对应 VM。
    QObject *workspace = obj(QStringLiteral("workspaceTabs"));
    QVERIFY(workspace != nullptr);
    m_shell->setLibraryVisible(false);
    m_shell->selectDomain(QStringLiteral("win10"));
    QVERIFY(QMetaObject::invokeMethod(workspace, "triggerTabAction",
                                      Q_ARG(QVariant, QStringLiteral("vm:ubuntu")),
                                      Q_ARG(QVariant, QStringLiteral("locate"))));
    QTRY_VERIFY(m_shell->libraryVisible());
    QTRY_COMPARE(m_shell->selectedDomain(), QStringLiteral("ubuntu"));

    // 3) 关闭其他标签（主页常驻）。
    m_shell->activateTab(QStringLiteral("tool:iso"));
    QVERIFY(QMetaObject::invokeMethod(workspace, "triggerTabAction",
                                      Q_ARG(QVariant, QStringLiteral("vm:ubuntu")),
                                      Q_ARG(QVariant, QStringLiteral("closeOthers"))));
    QTRY_COMPARE(m_shell->tabs().size(), 2);
    {
        QStringList remaining;
        for (const QVariant &t : m_shell->tabs())
            remaining << t.toMap().value(QStringLiteral("tabId")).toString();
        QVERIFY(remaining.contains(QStringLiteral("home")));
        QVERIFY(remaining.contains(QStringLiteral("vm:ubuntu")));
        QVERIFY(!remaining.contains(QStringLiteral("tool:iso")));
    }

    // 4) 关闭全部标签（主页常驻）。
    m_shell->openToolTab(QStringLiteral("env"));
    QTRY_COMPARE(m_shell->tabs().size(), 3);
    QVERIFY(QMetaObject::invokeMethod(workspace, "triggerTabAction",
                                      Q_ARG(QVariant, QStringLiteral("vm:ubuntu")),
                                      Q_ARG(QVariant, QStringLiteral("closeAll"))));
    QTRY_COMPARE(m_shell->tabs().size(), 1);
    QCOMPARE(m_shell->currentTab(), QStringLiteral("home"));

    // 5) 关闭单个标签。
    m_shell->openVmTab(QStringLiteral("ubuntu"));
    QTRY_COMPARE(m_shell->tabs().size(), 2);
    QVERIFY(QMetaObject::invokeMethod(workspace, "triggerTabAction",
                                      Q_ARG(QVariant, QStringLiteral("vm:ubuntu")),
                                      Q_ARG(QVariant, QStringLiteral("close"))));
    QTRY_COMPARE(m_shell->tabs().size(), 1);

    // 6) 全屏控制台隐藏菜单栏/工具栏/标签栏，Esc/再次切换恢复。
    m_shell->openVmTab(QStringLiteral("ubuntu"));
    QTRY_VERIFY(obj(QStringLiteral("vmTabView")) != nullptr);
    QObject *menuBar = obj(QStringLiteral("menuBar"));
    QObject *toolBar = obj(QStringLiteral("mainToolBar"));
    QObject *tabBar = obj(QStringLiteral("tabBar"));
    QVERIFY(menuBar && toolBar && tabBar);
    QTRY_VERIFY(menuBar->property("visible").toBool());
    QVERIFY(toolBar->property("visible").toBool());
    QVERIFY(tabBar->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("shortcutFullscreen")), "activated"));
    QTRY_VERIFY(m_root->property("consoleFullscreen").toBool());
    QTRY_VERIFY(!menuBar->property("visible").toBool());
    QVERIFY(!toolBar->property("visible").toBool());
    QVERIFY(!tabBar->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("shortcutFullscreen")), "activated"));
    QTRY_VERIFY(!m_root->property("consoleFullscreen").toBool());
    QTRY_VERIFY(menuBar->property("visible").toBool());
    QVERIFY(toolBar->property("visible").toBool());
    QVERIFY(tabBar->property("visible").toBool());

    // 7) 主窗口关闭确认：仍有运行中 VM 时拦截关闭并提示，取消后保持打开。
    QStringList running;
    QVERIFY(QMetaObject::invokeMethod(m_vm, "runningVmNames", Q_RETURN_ARG(QStringList, running)));
    QCOMPARE(running, QStringList({QStringLiteral("ubuntu")}));
    win->close();
    QObject *closeDlg = obj(QStringLiteral("closeVmConfirmDialog"));
    QVERIFY(closeDlg != nullptr);
    QTRY_VERIFY(closeDlg->property("visible").toBool());
    QVERIFY(win->isVisible());
    QVERIFY(closeDlg->property("message").toString().contains(QStringLiteral("ubuntu")));
    QObject *closeCancel = closeDlg->findChild<QObject *>(QStringLiteral("confirmCancel"));
    QVERIFY(closeCancel != nullptr);
    QVERIFY(QMetaObject::invokeMethod(closeCancel, "clicked"));
    QTRY_VERIFY(!closeDlg->property("visible").toBool());
    QVERIFY(win->isVisible());

    // 清理。
    m_shell->closeTab(QStringLiteral("vm:ubuntu"));
    QTRY_COMPARE(m_shell->tabs().size(), 1);
    m_shell->activateTab(QStringLiteral("home"));
    QTRY_VERIFY(obj(QStringLiteral("homeView")) != nullptr);
}

void TestQmlMatrix::test_contextMenuActions()
{
    // 经 libvirt 信号喂快照：VmController 与 IsoController 同步刷新（更换 ISO 弹层目标含 ubuntu）。
    {
        libvirtdata::Snapshot snap;
        snap.domains = {makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                        makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)};
        m_libvirt->snapshotReady(snap);
        QCoreApplication::processEvents();
    }
    {
        libvirtdata::DomainDetail detail = makeQmlDetail(QStringLiteral("ubuntu"),
                                                         vmstate::PowerState::Running);
        libvirtdata::DiskInfo cdrom;
        cdrom.target = QStringLiteral("sda");
        cdrom.bus = QStringLiteral("sata");
        cdrom.device = QStringLiteral("cdrom");
        cdrom.path = QStringLiteral("/iso/ubuntu-24.04.iso");
        detail.disks << cdrom;
        m_libvirt->domainDetailReady(QStringLiteral("ubuntu"), detail);
    }
    m_shell->selectDomain(QStringLiteral("ubuntu"));
    QCoreApplication::processEvents();
    QObject *lib = obj(QStringLiteral("libraryPanel"));
    QVERIFY(lib != nullptr);

    // 右键菜单项齐全（分配 §2.3）。
    QVERIFY(QMetaObject::invokeMethod(lib, "openContextMenu",
                                      Q_ARG(QVariant, QStringLiteral("ubuntu"))));
    QTRY_VERIFY(obj(QStringLiteral("libraryContextMenu"))->property("visible").toBool());
    for (const char *id : {"open", "settings", "snapshot", "media", "clone", "export",
                           "rename", "note", "log", "delete"})
        QVERIFY2(obj(QStringLiteral("libAction_") + QString::fromLatin1(id)) != nullptr, id);

    // 更换 ISO… → 主窗口公共 ISO 弹层（目标为右键 VM）。
    QVERIFY(QMetaObject::invokeMethod(lib, "triggerContextAction",
                                      Q_ARG(QVariant, QStringLiteral("media")),
                                      Q_ARG(QVariant, QStringLiteral("ubuntu"))));
    QObject *picker = obj(QStringLiteral("mainMediaPicker"));
    QTRY_VERIFY(picker != nullptr && picker->property("visible").toBool());
    QCOMPARE(picker->property("selectedTarget").toString(), QStringLiteral("ubuntu"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("mainmediaPickerCancel")), "clicked"));
    QTRY_VERIFY(!picker->property("visible").toBool());

    // 克隆… → VmActionDialog；运行中拒绝。
    QVERIFY(QMetaObject::invokeMethod(lib, "triggerContextAction",
                                      Q_ARG(QVariant, QStringLiteral("clone")),
                                      Q_ARG(QVariant, QStringLiteral("ubuntu"))));
    QObject *actionDlg = obj(QStringLiteral("vmActionDialogHost"));
    QVERIFY(actionDlg != nullptr);
    QTRY_VERIFY(actionDlg->property("visible").toBool());
    QCOMPARE(actionDlg->property("action").toString(), QStringLiteral("clone"));
    QTRY_VERIFY(obj(QStringLiteral("vmActionCloneName")) != nullptr);
    QCOMPARE(obj(QStringLiteral("vmActionCloneName"))->property("text").toString(),
             QStringLiteral("ubuntu-clone"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("vmActionConfirm")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("vmActionError"))->property("text").toString()
                .contains(QStringLiteral("关机")));
    actionDlg->setProperty("visible", false);
    QTRY_VERIFY(!actionDlg->property("visible").toBool());

    // 重命名：重名拒绝；合法名称下发，operationFinished 成功后关闭对话框。
    QVERIFY(QMetaObject::invokeMethod(lib, "triggerContextAction",
                                      Q_ARG(QVariant, QStringLiteral("rename")),
                                      Q_ARG(QVariant, QStringLiteral("ubuntu"))));
    QTRY_VERIFY(actionDlg->property("visible").toBool());
    QTRY_VERIFY(obj(QStringLiteral("vmActionName")) != nullptr);
    QCOMPARE(obj(QStringLiteral("vmActionName"))->property("text").toString(),
             QStringLiteral("ubuntu"));
    obj(QStringLiteral("vmActionName"))->setProperty("text", QStringLiteral("win10"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("vmActionConfirm")), "clicked"));
    QTRY_VERIFY(!obj(QStringLiteral("vmActionError"))->property("text").toString().isEmpty());
    obj(QStringLiteral("vmActionName"))->setProperty("text", QStringLiteral("ubuntu-renamed"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("vmActionConfirm")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("vmActionError"))->property("text").toString().isEmpty());
    QVERIFY(actionDlg->property("visible").toBool());
    m_libvirt->operationFinished(true, QStringLiteral("已重命名：ubuntu-renamed"));
    QTRY_VERIFY(!actionDlg->property("visible").toBool());

    // 备注：下发后成功关闭。
    QVERIFY(QMetaObject::invokeMethod(lib, "triggerContextAction",
                                      Q_ARG(QVariant, QStringLiteral("note")),
                                      Q_ARG(QVariant, QStringLiteral("ubuntu"))));
    QTRY_VERIFY(actionDlg->property("visible").toBool());
    QCOMPARE(actionDlg->property("action").toString(), QStringLiteral("note"));
    QTRY_VERIFY(obj(QStringLiteral("vmActionNote")) != nullptr);
    obj(QStringLiteral("vmActionNote"))->setProperty("text", QStringLiteral("hello note"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("vmActionConfirm")), "clicked"));
    QTRY_VERIFY(actionDlg->property("visible").toBool());
    m_libvirt->operationFinished(true, QStringLiteral("已保存备注"));
    QTRY_VERIFY(!actionDlg->property("visible").toBool());

    // 备份导出：运行中拒绝。
    QVERIFY(QMetaObject::invokeMethod(lib, "triggerContextAction",
                                      Q_ARG(QVariant, QStringLiteral("export")),
                                      Q_ARG(QVariant, QStringLiteral("ubuntu"))));
    QTRY_VERIFY(actionDlg->property("visible").toBool());
    QTRY_VERIFY(obj(QStringLiteral("vmActionExportDir")) != nullptr);
    obj(QStringLiteral("vmActionExportDir"))->setProperty("text", QStringLiteral("/tmp"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("vmActionConfirm")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("vmActionError"))->property("text").toString()
                .contains(QStringLiteral("关机")));
    actionDlg->setProperty("visible", false);
    QTRY_VERIFY(!actionDlg->property("visible").toBool());

    // 删除：确认下发；成功后清空选中并关闭对应 VM 标签。
    m_shell->openVmTab(QStringLiteral("ubuntu"));
    QTRY_VERIFY(obj(QStringLiteral("vmTabView")) != nullptr);
    QVERIFY(QMetaObject::invokeMethod(lib, "triggerContextAction",
                                      Q_ARG(QVariant, QStringLiteral("delete")),
                                      Q_ARG(QVariant, QStringLiteral("ubuntu"))));
    QTRY_VERIFY(actionDlg->property("visible").toBool());
    QCOMPARE(actionDlg->property("action").toString(), QStringLiteral("delete"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("vmActionConfirm")), "clicked"));
    QTRY_VERIFY(actionDlg->property("visible").toBool());
    m_libvirt->operationFinished(true, QStringLiteral("已删除虚拟机：ubuntu"));
    QTRY_VERIFY(!actionDlg->property("visible").toBool());
    QVERIFY(m_shell->selectedDomain().isEmpty());
    QTRY_COMPARE(m_shell->tabs().size(), 1);
    QCOMPARE(m_shell->currentTab(), QStringLiteral("home"));

    // 查看日志 → VmLogDialog 打开并绑定域。
    QVERIFY(QMetaObject::invokeMethod(lib, "triggerContextAction",
                                      Q_ARG(QVariant, QStringLiteral("log")),
                                      Q_ARG(QVariant, QStringLiteral("ubuntu"))));
    QObject *logDlg = obj(QStringLiteral("vmLogDialogHost"));
    QVERIFY(logDlg != nullptr);
    QTRY_VERIFY(logDlg->property("visible").toBool());
    QCOMPARE(logDlg->property("domain").toString(), QStringLiteral("ubuntu"));
    logDlg->setProperty("visible", false);
    QTRY_VERIFY(!logDlg->property("visible").toBool());

    // 恢复标准 VM 列表。
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
}

void TestQmlMatrix::test_shortcuts()
{
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
    m_shell->selectDomain(QStringLiteral("ubuntu"));
    m_shell->activateTab(QStringLiteral("home"));
    QTRY_VERIFY(obj(QStringLiteral("homeView")) != nullptr);

    // 快捷键对象齐全（分配 §3.12）。
    for (const char *name : {"shortcutNewVm", "shortcutImport", "shortcutConfig",
                             "shortcutFullscreen", "shortcutNextTab", "shortcutPrevTab",
                             "shortcutCloseTab", "shortcutRefresh", "shortcutQuit"})
        QVERIFY2(obj(QString::fromLatin1(name)) != nullptr, name);
    QCOMPARE(obj(QStringLiteral("shortcutQuit"))->property("sequence").toString(),
             QStringLiteral("Ctrl+Q"));

    // Ctrl+N → 新建向导。
    QSignalSpy wizardSpy(m_shell, &ShellState::wizardRequested);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("shortcutNewVm")), "activated"));
    QTRY_COMPARE(wizardSpy.count(), 1);
    QTRY_VERIFY(obj(QStringLiteral("createWizardHost"))->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("wizardCancel")), "clicked"));
    QTRY_VERIFY(!obj(QStringLiteral("createWizardHost"))->property("visible").toBool());

    // Ctrl+O → 导入对话框。
    QSignalSpy importSpy(m_shell, &ShellState::importRequested);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("shortcutImport")), "activated"));
    QTRY_COMPARE(importSpy.count(), 1);
    QTRY_VERIFY(obj(QStringLiteral("importDialogHost"))->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("importCancel")), "clicked"));
    QTRY_VERIFY(!obj(QStringLiteral("importDialogHost"))->property("visible").toBool());

    // Ctrl+G → 虚拟机设置（有选中 VM）。
    QSignalSpy configSpy(m_shell, &ShellState::configRequested);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("shortcutConfig")), "activated"));
    QTRY_COMPARE(configSpy.count(), 1);
    QTRY_VERIFY(obj(QStringLiteral("configDialogHost"))->property("visible").toBool());
    obj(QStringLiteral("configDialogHost"))->setProperty("visible", false);
    QTRY_VERIFY(!obj(QStringLiteral("configDialogHost"))->property("visible").toBool());

    // Ctrl+Tab / Ctrl+Shift+Tab 切换标签；Ctrl+W 关闭当前标签（主页不可关）。
    m_shell->openVmTab(QStringLiteral("ubuntu"));
    QTRY_VERIFY(obj(QStringLiteral("vmTabView")) != nullptr);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("shortcutNextTab")), "activated"));
    QTRY_COMPARE(m_shell->currentTab(), QStringLiteral("home"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("shortcutPrevTab")), "activated"));
    QTRY_COMPARE(m_shell->currentTab(), QStringLiteral("vm:ubuntu"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("shortcutCloseTab")), "activated"));
    QTRY_COMPARE(m_shell->tabs().size(), 1);
    QCOMPARE(m_shell->currentTab(), QStringLiteral("home"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("shortcutCloseTab")), "activated"));
    QTRY_COMPARE(m_shell->tabs().size(), 1);

    // Ctrl+Alt+Enter 切换控制台全屏；F5 刷新不崩溃。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("shortcutFullscreen")), "activated"));
    QTRY_VERIFY(m_root->property("consoleFullscreen").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("shortcutFullscreen")), "activated"));
    QTRY_VERIFY(!m_root->property("consoleFullscreen").toBool());
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("shortcutRefresh")), "activated"));
}

void TestQmlMatrix::test_statusBar()
{
    // 关闭遗留标签，只保留主页。
    {
        const QVariantList tabs = m_shell->tabs();
        for (const QVariant &t : tabs) {
            const QString id = t.toMap().value(QStringLiteral("tabId")).toString();
            if (id != QLatin1String("home"))
                m_shell->closeTab(id);
        }
    }
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
    libvirtdata::DomainDetail detail = makeQmlDetail(QStringLiteral("ubuntu"),
                                                     vmstate::PowerState::Running);
    libvirtdata::DiskInfo cdrom;
    cdrom.target = QStringLiteral("sda");
    cdrom.bus = QStringLiteral("sata");
    cdrom.device = QStringLiteral("cdrom");
    cdrom.format = QStringLiteral("raw");
    cdrom.path = QStringLiteral("/iso/ubuntu-24.04.iso");
    detail.disks << cdrom;
    m_libvirt->domainDetailReady(QStringLiteral("ubuntu"), detail);
    QCoreApplication::processEvents();
    m_shell->selectDomain(QStringLiteral("ubuntu"));
    m_shell->openVmTab(QStringLiteral("ubuntu"));
    QTRY_VERIFY(obj(QStringLiteral("vmTabView")) != nullptr);
    QTRY_VERIFY(obj(QStringLiteral("statusDeviceRow"))->property("visible").toBool());

    // VM 标签：设备项动态值（硬盘/光驱 ISO/NAT/无 USB/显卡）+ Ctrl+Alt 提示。
    QVERIFY(obj(QStringLiteral("statusDisk"))->property("text").toString()
            .contains(QStringLiteral("就绪")));
    QVERIFY(obj(QStringLiteral("statusCd"))->property("text").toString()
            .contains(QStringLiteral("ubuntu-24.04.iso")));
    QVERIFY(obj(QStringLiteral("statusNet"))->property("text").toString()
            .contains(QStringLiteral("NAT")));
    QVERIFY(obj(QStringLiteral("statusUsb"))->property("text").toString()
            .contains(QStringLiteral("无设备")));
    QVERIFY(obj(QStringLiteral("statusDisplay"))->property("text").toString()
            .contains(QStringLiteral("QXL")));
    QVERIFY(obj(QStringLiteral("statusHint"))->property("text").toString()
            .contains(QStringLiteral("Ctrl+Alt")));

    // 弹出光驱：详情更新后 CD-DVD 显示“空”。
    detail.disks.removeLast();
    m_libvirt->domainDetailReady(QStringLiteral("ubuntu"), detail);
    QTRY_VERIFY(obj(QStringLiteral("statusCd"))->property("text").toString()
                .contains(QStringLiteral("空")));

    // 关机态：提示改为“虚拟机未运行”。
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Shutoff, 2, 4096)});
    QTRY_COMPARE(m_shell->activeVmPowerState(), QStringLiteral("shutoff"));
    QTRY_COMPARE(obj(QStringLiteral("statusHint"))->property("text").toString(),
                 QStringLiteral("虚拟机未运行"));

    // 非 VM 标签（主页）：设备项隐藏。
    m_shell->activateTab(QStringLiteral("home"));
    QTRY_VERIFY(obj(QStringLiteral("homeView")) != nullptr);
    QTRY_VERIFY(!obj(QStringLiteral("statusDeviceRow"))->property("visible").toBool());
    m_shell->closeTab(QStringLiteral("vm:ubuntu"));
    QTRY_COMPARE(m_shell->tabs().size(), 1);

    // 还原标准 VM 列表。
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
}

void TestQmlMatrix::test_consoleView()
{
    // 运行态 VM：注入 SPICE 详情并打开 VM 标签 → ConsoleView 内嵌画面与工具栏。
    libvirtdata::DomainDetail detail;
    detail.name = QStringLiteral("ubuntu");
    detail.spice = true;
    detail.spiceListen = QStringLiteral("127.0.0.1");
    detail.spicePort = 5900;
    m_libvirt->domainDetailReady(QStringLiteral("ubuntu"), detail);

    m_shell->selectDomain(QStringLiteral("ubuntu"));
    m_shell->setActiveVmPowerState(QStringLiteral("running"));
    m_shell->openVmTab(QStringLiteral("ubuntu"));
    QTRY_VERIFY(obj(QStringLiteral("consoleView")) != nullptr);

    const QStringList ids{
        QStringLiteral("consoleToolbar"), QStringLiteral("consolePowerButton"),
        QStringLiteral("consoleIsoButton"),
        QStringLiteral("consoleCadButton"), QStringLiteral("consoleFitButton"),
        QStringLiteral("consoleFullButton"), QStringLiteral("consoleScreenshotButton"),
        QStringLiteral("consoleExternalButton"), QStringLiteral("consoleDisconnectButton"),
        QStringLiteral("consoleSpiceDisplay"), QStringLiteral("spicePlaceholder"),
        QStringLiteral("consoleHint"), QStringLiteral("consoleDisplayHost")
    };
    for (const QString &id : ids)
        QVERIFY2(obj(id) != nullptr, qPrintable(id));

    // 工具栏“发送按键”必须真实弹出菜单（菜单高度 > 0），而不是无响应。
    QVERIFY(obj(QStringLiteral("toolSendKeyMenu")) != nullptr);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("toolCad")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("toolSendKeyMenu"))->property("visible").toBool());
    QVERIFY(obj(QStringLiteral("toolSendKeyMenu"))->property("height").toDouble() > 100);
    obj(QStringLiteral("toolSendKeyMenu"))->setProperty("visible", false);
    QTRY_VERIFY(!obj(QStringLiteral("toolSendKeyMenu"))->property("visible").toBool());

    // 四端共用同一电源动作模型（控制台按钮/菜单均指向 Shell.powerActions）。
    // Popup 在首次打开时才实例化委托，先展开再查对象树。
    QObject *powerButton = obj(QStringLiteral("consolePowerButton"));
    QVERIFY(QMetaObject::invokeMethod(powerButton, "openMenu"));
    QTRY_VERIFY(obj(QStringLiteral("consolePowerMenu")) != nullptr);
    QObject *powerMenu = obj(QStringLiteral("consolePowerMenu"));
    QObject *shellActions = static_cast<QObject *>(m_shell->powerActions());
    QCOMPARE(powerButton->property("actions").value<QObject *>(), shellActions);
    QCOMPARE(powerMenu->property("actions").value<QObject *>(), shellActions);
    QVERIFY(obj(QStringLiteral("consoleExternalButton"))->property("visible").toBool()
            == (m_consoleCtl->backend() == QStringLiteral("external")));
    QVERIFY(obj(QStringLiteral("powerAction_forceoff")) != nullptr);
    QVERIFY(QMetaObject::invokeMethod(powerButton, "closeMenu"));

    // 危险项二次确认：取消不执行，确认才调用 Shell.invokePowerAction（不直接碰 libvirt）。
    QSignalSpy powerSpy(m_shell, &ShellState::powerActionInvoked);
    QVERIFY(QMetaObject::invokeMethod(powerMenu, "requestAction",
                                      Q_ARG(QVariant, QStringLiteral("forceoff")),
                                      Q_ARG(QVariant, true)));
    QObject *confirm = obj(QStringLiteral("consolePowerConfirm"));
    QVERIFY(confirm != nullptr);
    QTRY_VERIFY(confirm->property("visible").toBool());
    QVERIFY(confirm->property("message").toString().contains(QStringLiteral("强制关机")));
    QCOMPARE(powerSpy.count(), 0);
    QVERIFY(QMetaObject::invokeMethod(confirm, "accepted"));
    QTRY_COMPARE(powerSpy.count(), 1);
    QCOMPARE(powerSpy.at(0).at(0).toString(), QStringLiteral("forceoff"));

    // 更换 ISO 复用 P4 的 MediaPickerPopup（同一门控/候选），目标默认当前 VM。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("consoleIsoButton")), "clicked"));
    QObject *picker = obj(QStringLiteral("consoleMediaPicker"));
    QVERIFY(picker != nullptr);
    QTRY_VERIFY(picker->property("visible").toBool());
    QCOMPARE(picker->property("selectedTarget").toString(), QStringLiteral("ubuntu"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("mediaPickerCancel")), "clicked"));
    QTRY_VERIFY(!picker->property("visible").toBool());
    QCOMPARE(powerSpy.count(), 1);

    // CAD：builtin 走控制台会话；external 回退到 Shell 的 ctrlAltdel 电源动作（仍非强制关机）。
    QSignalSpy consoleSpy(m_consoleCtl, &ConsoleController::actionDispatched);
    const int powerBeforeCad = powerSpy.count();
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("consoleCadButton")), "clicked"));
    if (m_consoleCtl->backend() == QStringLiteral("builtin")) {
        QTRY_COMPARE(consoleSpy.count(), 1);
        QCOMPARE(consoleSpy.at(0).at(0).toString(), QStringLiteral("sendCtrlAltDel"));
        QCOMPARE(powerSpy.count(), powerBeforeCad);
    } else {
        QCOMPARE(consoleSpy.count(), 0);
        QTRY_VERIFY(powerSpy.count() > powerBeforeCad);
        QCOMPARE(powerSpy.last().at(0).toString(), QStringLiteral("ctrlAltdel"));
    }

    // 断开显示只移除 SPICE 会话，不影响电源/VM 标签。
    const int powerBeforeClose = powerSpy.count();
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("consoleDisconnectButton")), "clicked"));
    QTRY_COMPARE(m_consoleCtl->sessionCount(), 0);
    QCOMPARE(powerSpy.count(), powerBeforeClose);
    QCOMPARE(m_shell->currentTab(), QStringLiteral("vm:ubuntu"));

    // 无法自动调整分辨率时的可操作引导卡：展示原因，并可直达「选项 › 客户机工具」。
    QObject *consoleView = obj(QStringLiteral("consoleView"));
    QObject *hint = obj(QStringLiteral("guestToolsHint"));
    QVERIFY(consoleView != nullptr && hint != nullptr);
    QVERIFY(!hint->property("visible").toBool());
    consoleView->setProperty("guestToolsHintVisible", true);
    QTRY_VERIFY(hint->property("visible").toBool());
    QSignalSpy configToolsSpy(m_shell, &ShellState::configToolsRequested);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("guestToolsHintOpen")), "clicked"));
    QTRY_COMPARE(configToolsSpy.count(), 1);
    QTRY_VERIFY(!hint->property("visible").toBool());
    QObject *configDlg = obj(QStringLiteral("configDialogHost"));
    QVERIFY(configDlg != nullptr);
    QTRY_VERIFY(configDlg->property("visible").toBool());
    QTRY_COMPARE(configDlg->property("tab").toString(), QStringLiteral("options"));
    QCOMPARE(configDlg->property("activeKey").toString(), QStringLiteral("tools"));
    configDlg->setProperty("visible", false);
    QTRY_VERIFY(!configDlg->property("visible").toBool());

    m_shell->closeTab(QStringLiteral("vm:ubuntu"));
    QTRY_VERIFY(obj(QStringLiteral("consoleView")) == nullptr);
    QCOMPARE(powerSpy.count(), powerBeforeClose);
}

void TestQmlMatrix::test_vmShutdownKeepsAppOpen()
{
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
    m_shell->selectDomain(QStringLiteral("ubuntu"));
    m_shell->openVmTab(QStringLiteral("ubuntu"));
    auto *win = qobject_cast<QQuickWindow *>(m_root);
    QVERIFY(win != nullptr);
    win->show();
    QVERIFY(QTest::qWaitForWindowExposed(win));
    QTRY_VERIFY(obj(QStringLiteral("consoleView")) != nullptr);
    QSignalSpy powerSpy(m_shell, &ShellState::powerActionInvoked);

    emit m_libvirt->domainStateChanged(QStringLiteral("ubuntu"),
                                       int(vmstate::PowerState::Shutoff));
    QTRY_COMPARE(m_shell->activeVmPowerState(), QStringLiteral("shutoff"));
    QTest::qWait(200);
    QVERIFY(win->isVisible());
    QVERIFY(!m_engine->rootObjects().isEmpty());
    QCOMPARE(powerSpy.count(), 0);
    QVERIFY(obj(QStringLiteral("vmTabView")) != nullptr);
}

void TestQmlMatrix::test_switchHomeAndCloseVmTabKeepsConsoleSafe()
{
    // 回归：打开运行中虚拟机的控制台标签后，反复点击“主页”切走并关闭标签，
    // 不得因 ConsoleView/会话析构与 GLib 回调竞态导致进程崩溃。
    feedSnapshot({makeDomain(QStringLiteral("win10"), vmstate::PowerState::Shutoff, 4, 8192),
                  makeDomain(QStringLiteral("ubuntu"), vmstate::PowerState::Running, 2, 4096)});
    libvirtdata::DomainDetail detail;
    detail.name = QStringLiteral("ubuntu");
    detail.spice = true;
    detail.spiceListen = QStringLiteral("127.0.0.1");
    detail.spicePort = 5900;
    m_libvirt->domainDetailReady(QStringLiteral("ubuntu"), detail);

    m_shell->selectDomain(QStringLiteral("ubuntu"));
    m_shell->setActiveVmPowerState(QStringLiteral("running"));
    m_shell->openVmTab(QStringLiteral("ubuntu"));
    QTRY_VERIFY(obj(QStringLiteral("consoleView")) != nullptr);
    QTRY_COMPARE(m_consoleCtl->sessionCount(), 1);

    // 切到主页：ConsoleView 卸载并 closeConsole；再切回 VM 标签重新建连。
    // closeConsole 会清掉端点详情缓存，因此切回后模拟一次 domainDetailReady 回包。
    for (int i = 0; i < 4; ++i) {
        m_shell->activateTab(QStringLiteral("home"));
        QTRY_VERIFY(obj(QStringLiteral("homeView")) != nullptr);
        QTRY_COMPARE(m_consoleCtl->sessionCount(), 0);
        m_shell->activateTab(QStringLiteral("vm:ubuntu"));
        QTRY_VERIFY(obj(QStringLiteral("consoleView")) != nullptr);
        m_libvirt->domainDetailReady(QStringLiteral("ubuntu"), detail);
        QTRY_COMPARE(m_consoleCtl->sessionCount(), 1);
    }

    // 关闭 VM 标签：显示会话随之关闭，主页正常显示，进程与窗口仍存活。
    m_shell->closeTab(QStringLiteral("vm:ubuntu"));
    QTRY_VERIFY(obj(QStringLiteral("consoleView")) == nullptr);
    QTRY_VERIFY(obj(QStringLiteral("homeView")) != nullptr);
    QTRY_COMPARE(m_consoleCtl->sessionCount(), 0);
    QVERIFY(!m_engine->rootObjects().isEmpty());
}

void TestQmlMatrix::test_configDialogRunningStateGating()
{
    m_shell->selectDomain(QStringLiteral("ubuntu"));
    m_shell->activateTab(QStringLiteral("home"));

    if (QObject *existing = obj(QStringLiteral("configDialogHost")))
        existing->setProperty("visible", false);

    QVERIFY(QMetaObject::invokeMethod(m_shell, "configRequested"));
    QObject *configDlg = obj(QStringLiteral("configDialogHost"));
    QVERIFY(configDlg != nullptr);
    QTRY_VERIFY(configDlg->property("visible").toBool());
    m_libvirt->domainDetailReady(QStringLiteral("ubuntu"),
                                 makeQmlDetail(QStringLiteral("ubuntu"),
                                               vmstate::PowerState::Running));
    QTRY_VERIFY(m_configCtl->loaded());

    auto expectEnabled = [this](const char *name, bool expected) {
        QObject *o = obj(QString::fromLatin1(name));
        QVERIFY2(o != nullptr, name);
        QVERIFY2(o->property("enabled").toBool() == expected,
                 (QString::fromLatin1(name) + QStringLiteral(" enabled=%1 expected=%2")
                      .arg(o->property("enabled").toBool()).arg(expected)).toUtf8().constData());
    };
    auto expectEditable = [this](const char *name, bool expected) {
        QObject *o = obj(QString::fromLatin1(name));
        QVERIFY2(o != nullptr, name);
        QVERIFY2(o->property("editable").toBool() == expected,
                 (QString::fromLatin1(name) + QStringLiteral(" editable=%1 expected=%2")
                      .arg(o->property("editable").toBool()).arg(expected)).toUtf8().constData());
    };

    // 运行中：内存/处理器/显卡/引导顺序为冷修改（允许并重启生效），不得置灰。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configNav_memory")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("memorySpin")) != nullptr);
    expectEditable("memorySpinValue", true);
    expectEnabled("memoryUnitCombo", true);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configNav_cpu")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("vcpuSpin")) != nullptr);
    expectEnabled("vcpuSpin", true);

    // 运行中：硬盘增删改、迁移均为关机态专属，必须置灰；CD/DVD 挂载仍可用。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configNav_disk")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("diskAddPool")) != nullptr);
    expectEnabled("diskAddPool", false);
    expectEditable("diskAddSizeValue", false);
    expectEnabled("diskAddUnitCombo", false);
    expectEnabled("addDiskButton", false);
    expectEnabled("resizeDiskButton", false);
    expectEnabled("migrateDiskButton", false);
    expectEnabled("removeDiskButton", false);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configNav_cdrom")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("cdromSectionScroll")) != nullptr
                && obj(QStringLiteral("cdromSectionScroll"))->property("visible").toBool());
    // 重设计后「挂载到光驱」只在选中镜像后的待挂载条出现；运行中两个来源入口保持可用。
    expectEnabled("pickFromLibraryButton", true);
    expectEnabled("browseIsoButton", true);
    QVERIFY(obj(QStringLiteral("pendingPlaceholder")) != nullptr
            && obj(QStringLiteral("pendingPlaceholder"))->property("visible").toBool());

    // 运行中：克隆/备份导出输入与按钮、快照能力探测置灰；备注、电源项可用。
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configTabOptions")), "clicked"));
    // 选项页签会记忆上次停留的子页（跨对话框复用），先显式切到「常规」再断言门控。
    QTRY_VERIFY(obj(QStringLiteral("configNav_general")) != nullptr);
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configNav_general")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("generalNoteField")) != nullptr);
    expectEnabled("generalNoteField", true);
    expectEnabled("cloneNameField", false);
    expectEnabled("cloneLinkedSwitch", false);
    expectEnabled("cloneButton", false);
    expectEnabled("exportDirField", false);
    expectEnabled("exportButton", false);

    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configNav_power")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("powerAcpiButton")) != nullptr);
    expectEnabled("powerAcpiButton", true);
    expectEnabled("powerForceOffButton", true);
    expectEnabled("autostartSwitch", true);

    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configNav_snapshot")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("probeSnapshotOption")) != nullptr);
    expectEnabled("probeSnapshotOption", false);
    expectEnabled("openSnapshotManager", true);

    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configNav_advanced")), "clicked"));
    QTRY_VERIFY(obj(QStringLiteral("probeSnapshotAdvanced")) != nullptr);
    expectEnabled("probeSnapshotAdvanced", false);
    expectEnabled("sendCadButton", true);

    // 关机后：关机态专属选项恢复可用；仅运行态可用的关机/CAD 按钮置灰。
    m_libvirt->domainDetailReady(QStringLiteral("ubuntu"),
                                 makeQmlDetail(QStringLiteral("ubuntu"),
                                               vmstate::PowerState::Shutoff));
    QTRY_VERIFY(m_configCtl->isShutoff());
    QTRY_VERIFY(obj(QStringLiteral("probeSnapshotAdvanced"))->property("enabled").toBool());
    expectEnabled("probeSnapshotAdvanced", true);
    expectEnabled("sendCadButton", false);

    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configNav_power")), "clicked"));
    QTest::qWait(50);
    expectEnabled("powerAcpiButton", false);
    expectEnabled("powerForceOffButton", false);

    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configTabHardware")), "clicked"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configNav_disk")), "clicked"));
    QTest::qWait(50);
    expectEnabled("diskAddPool", true);
    expectEditable("diskAddSizeValue", true);
    expectEnabled("addDiskButton", true);

    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configTabOptions")), "clicked"));
    QVERIFY(QMetaObject::invokeMethod(obj(QStringLiteral("configNav_general")), "clicked"));
    QTest::qWait(50);
    expectEnabled("cloneNameField", true);
    expectEnabled("cloneButton", true);
    expectEnabled("exportDirField", true);
    expectEnabled("exportButton", true);

    QObject *cancel = obj(QStringLiteral("configCancel"));
    QVERIFY(cancel != nullptr);
    QVERIFY(QMetaObject::invokeMethod(cancel, "clicked"));
    configDlg->setProperty("visible", false);
    QTRY_VERIFY(!configDlg->property("visible").toBool());
}

QTEST_MAIN(TestQmlMatrix)
#include "test_qml_matrix.moc"
