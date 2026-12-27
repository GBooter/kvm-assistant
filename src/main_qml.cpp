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
#include "view/networkcontroller.h"
#include "view/serialconsolecontroller.h"
#include "view/settingscontroller.h"
#include "view/shellstate.h"
#include "view/snapshotcontroller.h"
#include "view/spicedisplayitem.h"
#include "view/storagecontroller.h"
#include "view/systemtheme.h"
#include "view/viewerinstallcontroller.h"
#include "view/vmcontroller.h"
#include "view/wizardcontroller.h"

#include <QGuiApplication>
#include <DGuiApplicationHelper>

#include <QCommandLineParser>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QQuickStyle>
#include <QtQml/qqml.h>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QString>
#include <QTimer>
#include <QWindow>

#include <unistd.h>

DGUI_USE_NAMESPACE
#include <QUrl>

#include <memory>

namespace {

// 可选启动阶段计时：KVM_STARTUP_PROFILE=1 时输出 [startup] 日志，默认零额外输出。
class StartupProfiler
{
public:
    StartupProfiler()
        : m_enabled(qEnvironmentVariableIsSet("KVM_STARTUP_PROFILE"))
    {
        if (m_enabled)
            m_timer.start();
    }

    void mark(const char *phase)
    {
        if (!m_enabled)
            return;
        qInfo().noquote() << QStringLiteral("[startup] %1=%2ms")
                                 .arg(QString::fromLatin1(phase))
                                 .arg(m_timer.elapsed());
    }

private:
    bool m_enabled = false;
    QElapsedTimer m_timer;
};

// 主题模式：system 跟随桌面，light/dark 强制覆盖（首选项 › 常规 › 主题）。
// 阶段 1：DTK 原生标题栏/对话框标题栏由 DTK 调色板取色，必须与 Tokens 的 darkTheme 同步；
// system 模式用 UnknownType 跟随系统（由 platform theme 推导），light/dark 固定调色板类型。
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

    if (guiHelper) {
        const DGuiApplicationHelper::ColorType wanted =
            mode == QLatin1String("dark")
                ? DGuiApplicationHelper::DarkType
                : (mode == QLatin1String("light") ? DGuiApplicationHelper::LightType
                                                  : DGuiApplicationHelper::UnknownType);
        if (guiHelper->paletteType() != wanted)
            guiHelper->setPaletteType(wanted);
    }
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
    // 2.0.11：-v/--version 与 -h/--help 是纯命令行输出，不应依赖 X11/显示服务器。
    // 无 DISPLAY 的 SSH/CI 环境下 QGuiApplication 构造会先于参数解析失败，
    // 故检测到这两个选项时提前切到 offscreen 平台插件；选项定义、输出文案与退出码
    // 仍由下方唯一的 QCommandLineParser 提供，不重复实现版本打印逻辑。
    for (int i = 1; i < argc; ++i) {
        const QByteArray arg(argv[i]);
        if (arg == "-v" || arg == "--version" || arg == "-h" || arg == "--help") {
            qputenv("QT_QPA_PLATFORM", "offscreen");
            break;
        }
    }
    StartupProfiler profiler;
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("kvm-assistant"));
    app.setApplicationVersion(QStringLiteral(APP_VERSION));
    app.setOrganizationName(QStringLiteral("kvmassistant"));
    // 窗口/任务栏/启动器图标与 desktop 文件同源；未安装图标主题时回退到内置资源。
    app.setDesktopFileName(QStringLiteral(APP_ID));
    QIcon windowIcon = QIcon::fromTheme(QStringLiteral(APP_ID));
    if (windowIcon.isNull())
        windowIcon = QIcon(QStringLiteral(":/qml/assets/app-icon.png"));
    app.setWindowIcon(windowIcon);
    profiler.mark("appCreated");

    // 阶段 1：QtQuick.Controls 统一走 Deepin 的 Chameleon 样式（薄壳转发 org.deepin.dtk 控件），
    // 必须在加载任何 QML 前设置。
    QQuickStyle::setStyle(QStringLiteral("Chameleon"));
    // 应用自身主题模式（system/light/dark）由 AppConfig 管理，不写回用户全局 DTK 偏好。
    DGuiApplicationHelper::setAttribute(DGuiApplicationHelper::DontSaveApplicationTheme, true);

    // 2.0.0 P7：系统主题 → Shell.darkTheme → Tokens.qml 单一色值源，亮/暗随系统切换即时重绘。
    auto *guiHelper = DGuiApplicationHelper::instance();
    // 系统活动色/字体（DDE Appearance1）→ 应用字体、调色板与 QML Tokens 同步。
    SystemTheme systemTheme;
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({QStringLiteral("smoke"),
                      QStringLiteral("离屏冒烟：加载 QML 后 1.5s 自动退出")});
    parser.process(app);
    const bool smokeMode = parser.isSet(QStringLiteral("smoke"));

    // 单实例：锁文件防止双开；第二实例通过本地 socket 请求已有窗口置前。
    // --smoke 保持可独立运行，避免 CI/离屏冒烟被用户已打开的实例拦截。
    QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtimeDir.isEmpty())
        runtimeDir = QDir::tempPath();
    QDir().mkpath(runtimeDir);
    const QString instanceKey =
        QStringLiteral("kvm-assistant-%1").arg(static_cast<qulonglong>(::getuid()));
    QLockFile instanceLock(QDir(runtimeDir).filePath(instanceKey + QStringLiteral(".lock")));
    if (!smokeMode && !instanceLock.tryLock(100)) {
        QLocalSocket existing;
        existing.connectToServer(instanceKey);
        if (existing.waitForConnected(400)) {
            existing.write("activate");
            existing.flush();
            existing.waitForBytesWritten(400);
        }
        qInfo() << "[single-instance] another instance is running; requested activation";
        return 0;
    }
    profiler.mark("cliReady");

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
    profiler.mark("baseObjects");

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
    ViewerInstallController viewerInstall(&packageKit, &helper, &shell);
    VmController vmController(&shell, &libvirt, &shell);
    vmController.setConfig(&config);
    ConfigController configController(&libvirt, &shell);
    configController.setConfig(&config);
    NetworkController networkController(&libvirt, &shell);
    SnapshotController snapshotController(&libvirt, &shell);
    StorageController storageController(&libvirt, &config);
    IsoController isoController(&libvirt, &config);
    EnvController envController(&libvirt, &orchestrator, &packageKit, &helper, &shell);
    WizardController wizardController(&libvirt, &config, &shell);
    ConsoleController consoleController(&libvirt, &config, &shell);
    SerialConsoleController serialConsoleController;
    profiler.mark("controllers");

    // P6：QQuickPaintedItem 注册为 KVM.Console 1.0 / SpicePaintItem（QML 包装层见 console/SpiceDisplayItem.qml）。
    qmlRegisterType<SpiceDisplayItem>("KVM.Console", 1, 0, "SpicePaintItem");

    QQmlApplicationEngine engine;
    // 安装后优先使用系统翻译目录；开发构建目录仅作为未安装时的兜底，
    // 避免安装到其它机器后仍去访问构建机路径导致英文翻译失效。
    // 同时兼容打包前缀为 /usr 与旧构建前缀 /usr/local 两种安装位置。
    const QString installedQm = QStringLiteral("/usr/share/kvm-assistant/translations/kvm-assistant_en.qm");
    QString qmPath = QStringLiteral(APP_TRANSLATIONS_DIR)
                     + QStringLiteral("/kvm-assistant_en.qm");
    if (!QFile::exists(qmPath) && QFile::exists(installedQm))
        qmPath = installedQm;
#ifdef KVM_QM_DIR
    const QString buildQmPath = QStringLiteral(KVM_QM_DIR)
                                + QStringLiteral("/kvm-assistant_en.qm");
    if (!QFile::exists(qmPath) && QFile::exists(buildQmPath))
        qmPath = buildQmPath;
#endif
    I18nController i18n(&engine, qmPath, &shell, &config);

    // 按持久化配置应用初始语言（P0 已实证的 retranslate 流程）。
    i18n.setLanguage(config.languageMode());

    // ---- 注入 QML context properties（契约见交付说明 §4）----
    engine.rootContext()->setContextProperty(QStringLiteral("Shell"), &shell);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &i18n);
    engine.rootContext()->setContextProperty(QStringLiteral("Settings"), &settings);
    engine.rootContext()->setContextProperty(QStringLiteral("ViewerInstall"), &viewerInstall);
    engine.rootContext()->setContextProperty(QStringLiteral("Vm"), &vmController);
    engine.rootContext()->setContextProperty(QStringLiteral("ConfigCtl"), &configController);
    engine.rootContext()->setContextProperty(QStringLiteral("NetworkCtl"), &networkController);
    engine.rootContext()->setContextProperty(QStringLiteral("SnapshotCtl"), &snapshotController);
    engine.rootContext()->setContextProperty(QStringLiteral("StorageCtl"), &storageController);
    engine.rootContext()->setContextProperty(QStringLiteral("IsoCtl"), &isoController);
    engine.rootContext()->setContextProperty(QStringLiteral("EnvCtl"), &envController);
    engine.rootContext()->setContextProperty(QStringLiteral("WizardCtl"), &wizardController);
    engine.rootContext()->setContextProperty(QStringLiteral("ConsoleCtl"), &consoleController);
    engine.rootContext()->setContextProperty(QStringLiteral("SerialCtl"), &serialConsoleController);
    engine.rootContext()->setContextProperty(QStringLiteral("SystemTheme"), &systemTheme);
    profiler.mark("engineReady");

    engine.load(QUrl(QStringLiteral("qrc:/qml/AppShell.qml")));
    if (engine.rootObjects().isEmpty()) {
        qCritical() << "[QML] failed to load AppShell.qml";
        libvirt.stop();
        return -1;
    }
    profiler.mark("qmlLoaded");

    qInfo() << "[QML] AppShell loaded, backend=qml";
    if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst())) {
        auto firstFrameLogged = std::make_shared<bool>(false);
        QObject::connect(window, &QQuickWindow::frameSwapped, &app,
                         [firstFrameLogged, &profiler]() {
            if (*firstFrameLogged)
                return;
            *firstFrameLogged = true;
            profiler.mark("firstFrame");
        });
    }

    QLocalServer instanceServer;
    if (!smokeMode) {
        QLocalServer::removeServer(instanceKey);
        instanceServer.setSocketOptions(QLocalServer::UserAccessOption);
        if (instanceServer.listen(instanceKey)) {
            QObject::connect(&instanceServer, &QLocalServer::newConnection, &app,
                             [&instanceServer, &engine]() {
                while (QLocalSocket *socket = instanceServer.nextPendingConnection()) {
                    socket->disconnectFromServer();
                    socket->deleteLater();
                }
                if (engine.rootObjects().isEmpty())
                    return;
                if (auto *window = qobject_cast<QWindow *>(engine.rootObjects().constFirst())) {
                    if (window->windowState() & Qt::WindowMinimized)
                        window->showNormal();
                    window->raise();
                    window->requestActivate();
                }
            });
        } else {
            qWarning() << "[single-instance] failed to listen" << instanceKey
                       << instanceServer.errorString();
        }
    }

    profiler.mark("windowReady");

    // 启动行为：持续记录标签会话；restore 模式恢复上次工作区标签（VM 域在首次快照后校验）。
    QObject::connect(&shell, &ShellState::tabsChanged, &shell,
                     [&shell]() { saveSession(shell); });
    QObject::connect(&shell, &ShellState::currentTabChanged, &shell,
                     [&shell]() { saveSession(shell); });
    if (config.startupBehavior() == QLatin1String("restore"))
        restoreSession(&shell, &libvirt);

    // P5：启动即检测环境并同步 chip/库/主页；未完成的环境安装按设置自动续装。
    envController.refresh();

    // default 存储池宿主机重启后应自动激活；若未激活或未设自启，首次快照到达时
    // 自动补齐（写操作在服务线程串行执行，不与环境管家修复冲突）。
    auto poolChecked = std::make_shared<bool>(false);
    auto ensureDefaultPoolReady = [&libvirt, poolChecked]() {
        if (*poolChecked || !libvirt.hasSnapshot())
            return;
        *poolChecked = true;
        for (const libvirtdata::PoolInfo &pool : libvirt.snapshot().pools) {
            if (pool.name == QLatin1String("default")
                && (!pool.active || !pool.autostart)) {
                libvirt.ensurePoolRunningAutostart(QStringLiteral("default"));
                break;
            }
        }
    };
    QObject::connect(&libvirt, &LibvirtService::snapshotReady, &app,
                     [ensureDefaultPoolReady](const libvirtdata::Snapshot &) {
                         ensureDefaultPoolReady();
                     });
    ensureDefaultPoolReady();

    // default NAT 网络宿主机重启后应自动激活；若未激活/未设自启，或仍使用 libvirt 默认
    // 网段 192.168.122.0/24（嵌套 libvirt 时会与虚拟机内部默认网络冲突，导致无法解析域名），
    // 首次快照到达时自动补齐/迁移。
    auto natChecked = std::make_shared<bool>(false);
    auto ensureDefaultNatReady = [&libvirt, natChecked]() {
        if (*natChecked || !libvirt.hasSnapshot())
            return;
        *natChecked = true;
        for (const libvirtdata::NetworkInfo &network : libvirt.snapshot().networks) {
            if (network.name == QLatin1String("default")) {
                if (!network.active || !network.autostart
                    || network.cidr == QLatin1String("192.168.122.0/24")) {
                    libvirt.ensureDefaultNetwork();
                }
                break;
            }
        }
    };
    QObject::connect(&libvirt, &LibvirtService::snapshotReady, &app,
                     [ensureDefaultNatReady](const libvirtdata::Snapshot &) {
                         ensureDefaultNatReady();
                     });
    ensureDefaultNatReady();

    // hostonly0 若仍是旧默认网段 192.168.150.0/24（或未激活/未自启），首次快照到达时
    // 自动迁移到新的默认建议网段 192.168.10.0/24 并补齐活动/自启；不存在时不主动创建。
    auto hostOnlyChecked = std::make_shared<bool>(false);
    auto ensureHostOnlyReady = [&libvirt, hostOnlyChecked]() {
        if (*hostOnlyChecked || !libvirt.hasSnapshot())
            return;
        *hostOnlyChecked = true;
        for (const libvirtdata::NetworkInfo &network : libvirt.snapshot().networks) {
            if (network.name == QLatin1String("hostonly0")) {
                if (!network.active || !network.autostart
                    || network.cidr == QStringLiteral("192.168.150.0/24")) {
                    libvirt.ensureHostOnlyNetwork();
                }
                break;
            }
        }
    };
    QObject::connect(&libvirt, &LibvirtService::snapshotReady, &app,
                     [ensureHostOnlyReady](const libvirtdata::Snapshot &) {
                         ensureHostOnlyReady();
                     });
    ensureHostOnlyReady();

    if (config.autoResumeSetup())
        envController.resume();

    if (smokeMode) {
        // QGuiApplication::quit() 在 DTK 主题插件下不结束事件循环；exit(0) 可靠退出。
        QTimer::singleShot(1500, &app, [&app]() { app.exit(0); });
    }

    profiler.mark("enteringLoop");
    const int rc = app.exec();
    profiler.mark("exit");
    libvirt.stop();
    return rc;
}
