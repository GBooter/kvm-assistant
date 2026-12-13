#include "vmconfigdialog.h"

#include "base/libvirtservice.h"
#include "ui/vmdetailpage.h"

#include <QHash>
#include <QPointer>
#include <QVBoxLayout>

VmConfigDialog::VmConfigDialog(const QString &name, LibvirtService *service, AppConfig *config,
                               QWidget *parent)
    : DDialog(parent)
    , m_name(name)
{
    // 窗口标题（标题栏 / 任务栏）带上虚拟机名；DDialog 内容区标题只写「虚拟机配置」——
    // 两者都写名字会在窗口里连着出现两遍「…linux2022」，而名字在正文的醒目标题里
    // 已经出现过一次了。
    setTitle(tr("虚拟机配置"));
    // DDialog 的 setTitle 只改窗口内的标题标签；独立窗口还必须有真正的 windowTitle，
    // 否则任务栏 / 窗口管理器里显示的是程序名，看不出这是哪台虚拟机的配置。
    setWindowTitle(tr("虚拟机配置 - %1").arg(name));
    // 配置表单本身按 760×660 设计（原内嵌时也是按这个宽度拉开的）。
    // 高度从 680 提到 740：「显示」分节字段较多，内容比可视区高，
    // 窗口矮一点就得靠滚动条看下面几项。
    setFixedSize(780, 740);

    m_page = new VmDetailPage(name, service, this);
    m_page->setAppConfig(config);

    auto *content = new QWidget(this);
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_page);
    addContent(content);

    // 六条 libvirt 信号：与原先「内嵌配置页」的接线逐条相同，只是宿主从详情栏换成窗口。
    connect(service, &LibvirtService::domainDetailReady, m_page, &VmDetailPage::setDetail);
    connect(service, &LibvirtService::snapshotsReady, m_page, &VmDetailPage::setSnapshots);
    connect(service, &LibvirtService::poolsReady, m_page, &VmDetailPage::setPools);
    connect(service, &LibvirtService::importProgress, m_page, &VmDetailPage::showCopyProgress);
    connect(service, &LibvirtService::isoImported, m_page, &VmDetailPage::handleIsoImported);
    connect(service, &LibvirtService::operationFinished, m_page, &VmDetailPage::showResult);
    connect(service, &LibvirtService::readFailed, m_page,
            [this](const QString &target, const QString &message) {
                if (target == m_name)
                    m_page->showReadError(tr("虚拟机"), message);
            });
    connect(m_page, &VmDetailPage::refreshRequested, this, [this, service] {
        service->requestDomainDetail(m_name);
        service->requestSnapshots(m_name);
    });

    service->requestDomainDetail(name);
    service->requestSnapshots(name);
    service->requestPools();
}

void VmConfigDialog::showDiskSection()
{
    if (m_page)
        m_page->showDiskSection();
}

VmConfigDialog *VmConfigDialog::reuseOrCreate(const QString &name, LibvirtService *service,
                                              AppConfig *config, QWidget *parent)
{
    // 同一台只留一个窗口：已开则激活，避免多个窗口各自订阅同一批信号。
    static QHash<QString, QPointer<VmConfigDialog>> openDialogs;
    if (auto existing = openDialogs.value(name)) {
        existing->raise();
        existing->activateWindow();
        return existing;
    }
    auto *dialog = new VmConfigDialog(name, service, config, parent);
    dialog->setAttribute(Qt::WA_DeleteOnClose, true);
    openDialogs.insert(name, dialog);
    QObject::connect(dialog, &QObject::destroyed, [name] { openDialogs.remove(name); });
    return dialog;
}
