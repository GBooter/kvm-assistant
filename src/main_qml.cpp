// 2.0.0 P7：唯一入口（QML 后端）。旧 Widgets main.cpp 已删除。
// 组合根：QGuiApplication → AppConfig → LibvirtService → ShellState/控制器 → QML 引擎。
#include "base/appconfig.h"
#include "base/helperclient.h"
#include "base/libvirtservice.h"
#include "base/packagekitservice.h"
#include "base/setuporchestrator.h"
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

#include <QGuiApplication>
#include <DGuiApplicationHelper>

#include <QCommandLineParser>
#include <QDebug>
#include <QDir>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QtQml/qqml.h>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QString>
#include <QTimer>

DGUI_USE_NAMESPACE
#include <QUrl>

#include <memory>

namespace {

// 主题模式：system 跟随桌面，light/dark 强制覆盖（首选项 › 常规 › 主题）。
void applyTheme(ShellState *shell, AppConfig *config, DGuiApplicationHelper *guiHelper)
{
    const QString mode = config ? config->themeMode() : QStringLiteral("system");
    bool dark = false;
    if (mode == QLatin1String("dark"))
        dark = true;
    else if (mode == QLatin1String("light"))
        dark = false;
    else
        dark = guiHelper && guiHelper->themeType() == DGuiApplicationHelper::DarkType;
    if (shell)
        shell->setDarkTheme(dark);
}

// 启动行为：记录当前工作区标签会话（供 startupBehavior=restore 下次启动恢复）。
void saveSession(const ShellState &shell)
{
    QStringList ids;
    for (const QVariant &value : shell.tabs()) {
        const QString id = value.toMap().value(QStringLiteral("tabId")).toString();
        if (!id.isEmpty() && id != QLatin1String("home"))
            ids << id;
    }
    QSettings settings;
    settings.setValue(QStringLiteral("ui/sessionTabs"), ids);
    settings.setValue(QStringLiteral("ui/sessionCurrentTab"), shell.currentTab());
}

// restore 模式：立即恢复工具标签；VM 标签等首次域快照到达后只打开仍存在的域。
void restoreSession(ShellState *shell, LibvirtService *libvirt)
{
    QSettings settings;
    const QStringList ids = settings.value(QStringLiteral("ui/sessionTabs")).toStringList();
    const QString current = settings.value(QStringLiteral("ui/sessionCurrentTab")).toString();
    QStringList vmDomains;
    for (const QString &id : ids) {
        if (id.startsWith(QStringLiteral("tool:")))
            shell->openToolTab(id.mid(5));
        else if (id.startsWith(QStringLiteral("vm:")))
            vmDomains << id.mid(3);
    }
    auto activateCurrent = [shell, current](const QSet<QString> &known) {
        if (current.startsWith(QStringLiteral("vm:"))) {
            if (known.contains(current.mid(3)))
                shell->activateTab(current);
        } else if (current == QLatin1String("home") || current.startsWith(QStringLiteral("tool:"))) {
            shell->activateTab(current);
        }
    };
    if (vmDomains.isEmpty() || !libvirt) {
        activateCurrent({});
        return;
    }
    auto connection = std::make_shared<QMetaObject::Connection>();
    *connection = QObject::connect(
        libvirt, &LibvirtService::snapshotReady, shell,
        [shell, vmDomains, activateCurrent, connection](const libvirtdata::Snapshot &snapshot) {
            QObject::disconnect(*connection);
            QSet<QString> names;
            for (const libvirtdata::DomainInfo &domain : snapshot.domains)
                names.insert(domain.name);
            for (const QString &domain : vmDomains) {
                if (names.contains(domain))
                    shell->openVmTab(domain);
            }
            activateCurrent(names);
        });
}

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("kvm-assistant"));
    app.setApplicationVersion(QStringLiteral(APP_VERSION));
    app.setOrganizationName(QStringLiteral("kvmassistant"));

    // 2.0.0 P7：系统主题 → Shell.darkTheme → Tokens.qml 单一色值源，亮/暗随系统切换即时重绘。
    auto *guiHelper = DGuiApplicationHelper::instance();
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addOption({QStringLiteral("smoke"),
                      QStringLiteral("离屏冒烟：加载 QML 后 1.5s 自动退出")});
    parser.process(app);

    // ---- base 核心对象 ----
    AppConfig config;
    LibvirtService libvirt;
    libvirt.start();

    // P5：环境管家/向导依赖的包事务、特权助手与编排器（与 widgets 入口相同组合方式）。
    HelperClient helper;
    PackageKitService packageKit;
    const QString setupStateDir =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(setupStateDir);
    SetupOrchestrator orchestrator(&packageKit, &helper, &libvirt, setupStateDir);

    // ---- 视图状态与控制器 ----
    ShellState shell;
    applyTheme(&shell, &config, guiHelper);
    QObject::connect(guiHelper, &DGuiApplicationHelper::themeTypeChanged, &shell,
                     [&shell, &config, guiHelper](DGuiApplicationHelper::ColorType) {
                         applyTheme(&shell, &config, guiHelper);
                     });
    QObject::connect(&config, &AppConfig::changed, &shell,
                     [&shell, &config, guiHelper](const QString &key) {
                         if (key == QLatin1String("themeMode"))
                             applyTheme(&shell, &config, guiHelper);
                     });
    AppController appController(&shell, &config, &libvirt, &shell);
    SettingsController settings(&config, &shell);
    VmController vmController(&shell, &libvirt, &shell);
    vmController.setConfig(&config);
    ConfigController configController(&libvirt, &shell);
    configController.setConfig(&config);
    SnapshotController snapshotController(&libvirt, &shell);
    StorageController storageController(&libvirt, &config);
    IsoController isoController(&libvirt, &config);
    EnvController envController(&libvirt, &orchestrator, &packageKit, &helper, &shell);
    WizardController wizardController(&libvirt, &config, &shell);
    ConsoleController consoleController(&libvirt, &config, &shell);

    // P6：QQuickPaintedItem 注册为 KVM.Console 1.0 / SpicePaintItem（QML 包装层见 console/SpiceDisplayItem.qml）。
    qmlRegisterType<SpiceDisplayItem>("KVM.Console", 1, 0, "SpicePaintItem");

    QQmlApplicationEngine engine;
#ifdef KVM_QM_DIR
    const QString qmPath = QStringLiteral(KVM_QM_DIR) + QStringLiteral("/kvm-assistant_en.qm");
#else
    const QString qmPath = QStringLiteral(APP_TRANSLATIONS_DIR)
                         + QStringLiteral("/kvm-assistant_en.qm");
#endif
    I18nController i18n(&engine, qmPath, &shell, &config);

    // 按持久化配置应用初始语言（P0 已实证的 retranslate 流程）。
    i18n.setLanguage(config.languageMode());

    // ---- 注入 QML context properties（契约见交付说明 §4）----
    engine.rootContext()->setContextProperty(QStringLiteral("Shell"), &shell);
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
    if (engine.rootObjects().isEmpty()) {
        qCritical() << "[QML] failed to load AppShell.qml";
        libvirt.stop();
        return -1;
    }

    qInfo() << "[QML] AppShell loaded, backend=qml";

    // 启动行为：持续记录标签会话；restore 模式恢复上次工作区标签（VM 域在首次快照后校验）。
    QObject::connect(&shell, &ShellState::tabsChanged, &shell,
                     [&shell]() { saveSession(shell); });
    QObject::connect(&shell, &ShellState::currentTabChanged, &shell,
                     [&shell]() { saveSession(shell); });
    if (config.startupBehavior() == QLatin1String("restore"))
        restoreSession(&shell, &libvirt);

    // P5：启动即检测环境并同步 chip/库/主页；未完成的环境安装按设置自动续装。
    envController.refresh();
    if (config.autoResumeSetup())
        envController.resume();

    if (parser.isSet(QStringLiteral("smoke"))) {
        // QGuiApplication::quit() 在 DTK 主题插件下不结束事件循环；exit(0) 可靠退出。
        QTimer::singleShot(1500, &app, [&app]() { app.exit(0); });
    }

    const int rc = app.exec();
    libvirt.stop();
    return rc;
}
