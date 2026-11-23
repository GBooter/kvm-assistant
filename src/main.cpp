#include "ui/mainwindow.h"

#include "base/libvirtservice.h"
#include "ui/vmlistmodel.h"
#include "ui/vmlistpage.h"
#include "ui/wizard/createwizard.h"

#include <DApplication>

#include <QCommandLineParser>
#include <QIcon>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>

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
    app.setProductIcon(QIcon::fromTheme(QStringLiteral("computer")));
    app.setApplicationLicense(QStringLiteral("GPL-3.0-or-later"));
    app.setLicensePath(QStringLiteral("/usr/share/common-licenses/GPL-3"));
    app.setApplicationDescription(QObject::tr(
        "A friendly KVM virtual machine assistant for deepin.\n"
        "This is not an official deepin application."));
    app.setApplicationHomePage(QStringLiteral("https://github.com/kvmassistant/kvm-assistant"));
    app.setAutoActivateWindows(true);

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.process(app);

    if (!app.setSingleInstance(QStringLiteral(APP_ID)))
        return 0;

    // 组合根：UI 不直接调用 libvirt，服务在工作线程内只读连接 qemu:///system。
    LibvirtService libvirt;
    VmListModel vmModel;
    auto *vmPage = new VmListPage(&vmModel, &libvirt);

    QObject::connect(&libvirt, &LibvirtService::snapshotReady,
                     &vmModel, &VmListModel::setSnapshot);
    QObject::connect(&libvirt, &LibvirtService::connectionChanged,
                     vmPage, &VmListPage::setConnectionState);
    QObject::connect(&libvirt, &LibvirtService::operationFinished,
                     vmPage, &VmListPage::showOperationResult);
    QObject::connect(vmPage, &VmListPage::refreshRequested,
                     &libvirt, &LibvirtService::refresh);
    QObject::connect(vmPage, &VmListPage::createRequested,
                     [&libvirt, &vmModel, vmPage] {
                         auto *wizard = new CreateWizard(&libvirt, vmModel.domainNames(), vmPage);
                         wizard->setAttribute(Qt::WA_DeleteOnClose);
                         wizard->show();
                     });

    MainWindow window(vmPage);
    window.show();

    libvirt.start();
    const int exitCode = app.exec();
    libvirt.stop();
    return exitCode;
}
