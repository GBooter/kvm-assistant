#include "ui/mainwindow.h"

#include "base/helperclient.h"
#include "base/appconfig.h"
#include "base/libvirtservice.h"
#include "base/viewerlauncher.h"
#include "base/viewersession.h"
#include "base/packagekitservice.h"
#include "base/setuporchestrator.h"
#include "ui/envmanagerpage.h"
#include "ui/isolibrarypage.h"
#include "ui/storagepage.h"
#include "ui/vmdetailpage.h"
#include "ui/vmlistmodel.h"
#include "ui/vmlistpage.h"
#include "ui/wizard/createwizard.h"

#include <DApplication>
#include <DGuiApplicationHelper>

#include <QCommandLineParser>
#include <QDialog>
#include <QDir>
#include <QIcon>
#include <QLibraryInfo>
#include <QLocale>
#include <QPointer>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTimer>
#include <QTranslator>
#include <QVBoxLayout>

DWIDGET_USE_NAMESPACE

// qtbase 目录单独加载，否则 Qt 内建字符串仍是英文（C8）。
static void loadTranslations(DApplication &app)
{
    app.loadTranslator();

    const QString locale = QLocale::system().name();
    const QStringList dirs{
        app.applicationDirPath() + QStringLiteral("/translations"),
        QStringLiteral(APP_TRANSLATIONS_DIR),
    };
    for (const QString &dir : dirs) {
        auto *translator = new QTranslator(&app);
        if (translator->load(QStringLiteral("kvm-assistant_") + locale, dir)) {
            app.installTranslator(translator);
            break;
        }
        delete translator;
    }

    auto *qtbase = new QTranslator(&app);
    if (qtbase->load(QStringLiteral("qtbase_") + locale,
                     QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
        app.installTranslator(qtbase);
    } else {
        delete qtbase;
    }
}

int main(int argc, char *argv[])
{
    DApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("kvm-assistant"));
    app.setApplicationVersion(QStringLiteral(APP_VERSION));
    app.setOrganizationName(QStringLiteral("kvmassistant"));

    // 必须先于任何 tr() 取值：productName/description 会被窗口标题与关于页缓存，
    // 晚加载就永久固定成英文。
    loadTranslations(app);

    app.setProductName(QObject::tr("KVM Assistant"));
    QIcon productIcon = QIcon::fromTheme(QStringLiteral(APP_ID));
    if (productIcon.isNull())
        productIcon = QIcon::fromTheme(QStringLiteral("computer"));
    app.setProductIcon(productIcon);
    app.setApplicationLicense(QStringLiteral("GPL-3.0-or-later"));
    app.setLicensePath(QStringLiteral("/usr/share/common-licenses/GPL-3"));
    app.setApplicationDescription(QObject::tr(
        "A friendly KVM virtual machine assistant for deepin.\n"
        "This is not an official deepin application."));
    app.setApplicationHomePage(QStringLiteral("https://github.com/kvmassistant/kvm-assistant"));
    app.setAutoActivateWindows(true);

    // 让 virt-viewer 继承主程序亮/暗主题：注册主题读取器，base 层不依赖 DTK。
    viewer::setThemeProvider([] {
        auto *helper = DGuiApplicationHelper::instance();
        return helper ? viewer::gtkThemeName(static_cast<int>(helper->themeType()))
                      : QString();
    });

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.process(app);

    if (!app.setSingleInstance(QStringLiteral(APP_ID)))
        return 0;

    // 组合根：UI 不直接调用 libvirt，服务在工作线程内只读连接 qemu:///system。
    LibvirtService libvirt;
    HelperClient helper;
    PackageKitService packageKit;
    const QString setupStateDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(setupStateDir);
    SetupOrchestrator orchestrator(&packageKit, &helper, &libvirt, setupStateDir);
    AppConfig appConfig;
    VmListModel vmModel;
    auto *vmPage = new VmListPage(&vmModel, &libvirt, &helper);
    auto *storagePage = new StoragePage(&libvirt);
    auto *isoPage = new IsoLibraryPage(&libvirt, &vmModel);
    auto *envPage = new EnvManagerPage(&libvirt);
    vmPage->setAppConfig(&appConfig);
    isoPage->setAppConfig(&appConfig);
    envPage->setAppConfig(&appConfig);
    envPage->setOrchestrator(&orchestrator);
    envPage->setPackageKit(&packageKit);
    envPage->setHelper(&helper);

    QObject::connect(&libvirt, &LibvirtService::snapshotReady,
                     &vmModel, &VmListModel::setSnapshot);
    QObject::connect(&libvirt, &LibvirtService::connectionChanged,
                     vmPage, &VmListPage::setConnectionState);
    QObject::connect(&libvirt, &LibvirtService::operationFinished,
                     vmPage, &VmListPage::showOperationResult);
    QObject::connect(&libvirt, &LibvirtService::poolsReady,
                     vmPage, &VmListPage::setPools);
    QObject::connect(&libvirt, &LibvirtService::importProgress,
                     vmPage, &VmListPage::showImportProgress);
    QObject::connect(vmPage, &VmListPage::refreshRequested,
                     &libvirt, &LibvirtService::refresh);
    QObject::connect(vmPage, &VmListPage::createRequested,
                     [&libvirt, &vmModel, &appConfig, vmPage] {
                         auto *wizard = new CreateWizard(&libvirt, vmModel.domainNames(), vmPage);
                         wizard->setAppConfig(&appConfig);
                         wizard->setAttribute(Qt::WA_DeleteOnClose);
                         wizard->show();
                     });

    // ---- 存储池页 ----
    QObject::connect(&libvirt, &LibvirtService::poolsReady,
                     storagePage, &StoragePage::setPools);
    QObject::connect(&libvirt, &LibvirtService::operationFinished,
                     storagePage, &StoragePage::showResult);
    QObject::connect(storagePage, &StoragePage::refreshRequested,
                     &libvirt, &LibvirtService::requestPools);
    QObject::connect(&libvirt, &LibvirtService::readFailed,
                     storagePage, [storagePage](const QString &target, const QString &message) {
                         if (target == QObject::tr("存储池"))
                             storagePage->showReadError(target, message);
                     });
    QObject::connect(&libvirt, &LibvirtService::connectionChanged,
                     storagePage, [&libvirt](bool connected, const QString &) {
                         if (connected)
                             libvirt.requestPools();
                     });

    // ---- ISO 库页 ----
    QObject::connect(&libvirt, &LibvirtService::poolsReady,
                     isoPage, &IsoLibraryPage::setPools);
    QObject::connect(&libvirt, &LibvirtService::operationFinished,
                     isoPage, &IsoLibraryPage::showResult);
    QObject::connect(&libvirt, &LibvirtService::importProgress,
                     isoPage, &IsoLibraryPage::showImportProgress);
    QObject::connect(isoPage, &IsoLibraryPage::refreshRequested,
                     &libvirt, &LibvirtService::requestPools);

    // ---- 详情页（按需打开，同一时间只保留一个） ----
    static QPointer<QDialog> detailDialog;
    QObject::connect(vmPage, &VmListPage::configureRequested,
                     [&libvirt, &appConfig](const QString &name) {
                         if (detailDialog)
                             detailDialog->close();

                         auto *dialog = new QDialog;
                         dialog->setAttribute(Qt::WA_DeleteOnClose);
                         dialog->setWindowTitle(QObject::tr("配置 - %1").arg(name));
                         dialog->resize(900, 620);

                         auto *layout = new QVBoxLayout(dialog);
                         auto *page = new VmDetailPage(name, &libvirt, dialog);
                         page->setAppConfig(&appConfig);
                         layout->addWidget(page);
                         detailDialog = dialog;

                         QObject::connect(&libvirt, &LibvirtService::domainDetailReady,
                                          page, &VmDetailPage::setDetail);
                         QObject::connect(&libvirt, &LibvirtService::snapshotsReady,
                                          page, &VmDetailPage::setSnapshots);
                         QObject::connect(&libvirt, &LibvirtService::poolsReady,
                                          page, &VmDetailPage::setPools);
                         QObject::connect(&libvirt, &LibvirtService::importProgress,
                                          page, &VmDetailPage::showCopyProgress);
                         QObject::connect(&libvirt, &LibvirtService::isoImported,
                                          page, &VmDetailPage::handleIsoImported);
                         QObject::connect(&libvirt, &LibvirtService::operationFinished,
                                          page, &VmDetailPage::showResult);
                         QObject::connect(&libvirt, &LibvirtService::readFailed,
                                          page, [page, name](const QString &target,
                                                             const QString &message) {
                                              if (target == name)
                                                  page->showReadError(QObject::tr("虚拟机"), message);
                                          });
                         QObject::connect(page, &VmDetailPage::refreshRequested,
                                          [&libvirt, name] {
                                              libvirt.requestDomainDetail(name);
                                              libvirt.requestSnapshots(name);
                                          });

                         dialog->show();
                         libvirt.requestDomainDetail(name);
                         libvirt.requestSnapshots(name);
                         libvirt.requestPools();
                     });

    auto *storageTabs = new QTabWidget;
    storageTabs->addTab(storagePage, QObject::tr("存储池"));
    storageTabs->addTab(isoPage, QObject::tr("ISO 库"));

    // 单窗口标签页模式：会话管理器由应用持有，注入列表页（打开显示时登记）
    // 与主窗口（标签栏置前/关闭）。开关关闭时两条路径都不走它，行为与旧版一致。
    viewer::ViewerSessionManager viewerSessions;
    vmPage->setViewerIntegration(&appConfig, &viewerSessions);

    MainWindow window(envPage, vmPage, storageTabs, &appConfig);
    window.setViewerIntegration(&appConfig, &viewerSessions);

    // 消除首次启动黑闪：先让 libvirt 工作线程跑起来取首帧数据，
    // 再用 singleShot(0) 把 show 推到事件循环首个 tick——此时窗口布局、
    // 样式与首帧内容已就绪，避免先显示一块黑色空白区域再填充内容。
    libvirt.start();
    QTimer::singleShot(0, &window, [&window] { window.show(); });

    const int exitCode = app.exec();
    libvirt.stop();
    return exitCode;
}
