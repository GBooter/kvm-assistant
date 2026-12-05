#include "vmdetailpage.h"

#include "base/libvirtservice.h"
#include "base/clonelogic.h"
#include "base/domaincopy.h"
#include "base/errorl10n.h"
#include "base/appconfig.h"
#include "base/vmconfiglogic.h"
#include "base/vmstate.h"
#include "base/viewerlauncher.h"
#include "base/wizardlogic.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFont>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressDialog>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QSysInfo>
#include <QTabBar>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QThread>
#include <QTreeView>
#include <QVBoxLayout>

#include <functional>

namespace {

capability::PowerState gateState(vmstate::PowerState state)
{
    switch (state) {
    case vmstate::PowerState::Shutoff:
        return capability::PowerState::Shutoff;
    case vmstate::PowerState::Running:
        return capability::PowerState::Running;
    default:
        // 暂停/休眠/崩溃/未知按更保守的“非关机”处理。
        return capability::PowerState::Paused;
    }
}

QString firmwareText(bool uefi)
{
    return uefi ? QStringLiteral("UEFI（pflash）") : QStringLiteral("BIOS");
}

QString bootDeviceText(const QString &device)
{
    if (device == QLatin1String("hd"))
        return QStringLiteral("硬盘");
    if (device == QLatin1String("cdrom"))
        return QStringLiteral("光驱");
    if (device == QLatin1String("network"))
        return QStringLiteral("网络");
    if (device == QLatin1String("fd"))
        return QStringLiteral("软盘");
    return device;
}

int hostMemoryMiB()
{
    QFile file(QStringLiteral("/proc/meminfo"));
    if (!file.open(QIODevice::ReadOnly))
        return 4096;
    const QString line = QString::fromLatin1(file.readLine());
    const QStringList parts =
        line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if (parts.size() < 2)
        return 4096;
    bool ok = false;
    const qint64 kib = parts.at(1).toLongLong(&ok);
    return ok ? int(kib / 1024) : 4096;
}

} // namespace

VmDetailPage::VmDetailPage(const QString &domainName, LibvirtService *service, QWidget *parent)
    : QWidget(parent)
    , m_domainName(domainName)
    , m_service(service)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 12, 16, 12);
    layout->setSpacing(8);

    // ---- 头部 ----
    auto *header = new QHBoxLayout;
    auto *title = new QLabel(domainName, this);
    QFont titleFont = title->font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() + 2);
    title->setFont(titleFont);

    m_stateLabel = new QLabel(tr("正在读取…"), this);
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("statusLabel"));
    m_status->setWordWrap(true);

    auto *refresh = new QPushButton(tr("刷新"), this);
    connect(refresh, &QPushButton::clicked, this, &VmDetailPage::refreshRequested);
    m_cloneButton = new QPushButton(tr("克隆…"), this);
    m_cloneButton->setObjectName(QStringLiteral("cloneDomain"));
    connect(m_cloneButton, &QPushButton::clicked, this, &VmDetailPage::cloneDomain);

    header->addWidget(title);
    header->addWidget(m_stateLabel);
    header->addStretch();
    header->addWidget(m_status, 1);
    header->addWidget(m_cloneButton);
    header->addWidget(refresh);
    layout->addLayout(header);

    // ---- 六标签 ----
    auto *tabs = new QTabBar(this);
    tabs->setExpanding(false);
    tabs->addTab(tr("计算"));
    tabs->addTab(tr("磁盘与存储"));
    tabs->addTab(tr("快照"));
    tabs->addTab(tr("网络"));
    tabs->addTab(tr("引导"));
    tabs->addTab(tr("显示"));

    auto *pages = new QStackedWidget(this);
    pages->addWidget(buildComputeTab());
    m_diskPage = buildDiskTab();
    pages->addWidget(m_diskPage);
    pages->addWidget(buildSnapshotTab());
    pages->addWidget(buildNetworkTab());
    pages->addWidget(buildBootTab());
    pages->addWidget(buildDisplayTab());
    connect(tabs, &QTabBar::currentChanged, pages, &QStackedWidget::setCurrentIndex);

    layout->addWidget(tabs);
    layout->addWidget(pages, 1);

    // ---- 统一事务栏 ----
    auto *bar = new QHBoxLayout;
    m_previewLabel = new QLabel(this);
    m_previewLabel->setWordWrap(true);
    m_applyButton = new QPushButton(tr("应用"), this);
    m_applyButton->setObjectName(QStringLiteral("applyConfig"));
    m_revertButton = new QPushButton(tr("恢复"), this);
    m_revertButton->setObjectName(QStringLiteral("revertConfig"));
    bar->addWidget(m_previewLabel, 1);
    bar->addWidget(m_revertButton);
    bar->addWidget(m_applyButton);
    layout->addLayout(bar);

    connect(m_applyButton, &QPushButton::clicked, this, &VmDetailPage::applyPending);
    connect(m_revertButton, &QPushButton::clicked, this, &VmDetailPage::revertPending);
    updateTransactionUi();
}

QString VmDetailPage::domainName() const
{
    return m_domainName;
}

QWidget *VmDetailPage::buildComputeTab()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    auto *form = new QFormLayout;

    const int hostCores = qMax(1, QThread::idealThreadCount());
    const qint64 hostMiB = qMax<qint64>(512, hostMemoryMiB());

    m_vcpuSpin = new QSpinBox(page);
    m_vcpuSpin->setObjectName(QStringLiteral("vcpuSpin"));
    m_vcpuSpin->setRange(1, hostCores);
    m_vcpuSpin->setSuffix(tr(" 核"));
    m_memorySpin = new QSpinBox(page);
    m_memorySpin->setObjectName(QStringLiteral("memorySpin"));
    m_memorySpin->setRange(256, int(hostMiB));
    m_memorySpin->setSingleStep(256);
    m_memorySpin->setSuffix(tr(" MiB"));
    m_firmwareValue = new QLabel(QStringLiteral("-"), page);
    m_noteValue = new QLabel(QStringLiteral("-"), page);
    m_noteValue->setWordWrap(true);

    form->addRow(tr("CPU 核心数"), m_vcpuSpin);
    form->addRow(tr("内存"), m_memorySpin);
    form->addRow(tr("固件"), m_firmwareValue);
    form->addRow(tr("备注"), m_noteValue);
    layout->addLayout(form);

    m_computeHint = new QLabel(page);
    m_computeHint->setWordWrap(true);
    layout->addWidget(m_computeHint);
    layout->addStretch();

    connect(m_vcpuSpin, &QSpinBox::valueChanged, this, [this](int value) {
        m_transaction.setPending(QStringLiteral("vcpu"), QString::number(value));
        updateTransactionUi();
    });
    connect(m_memorySpin, &QSpinBox::valueChanged, this, [this](int value) {
        m_transaction.setPending(QStringLiteral("memory"), QString::number(value));
        updateTransactionUi();
    });
    return page;
}

QWidget *VmDetailPage::buildDiskTab()
{
    auto *page = new QWidget(this);
    page->setObjectName(QStringLiteral("diskTab"));
    // M3a-⑨：磁盘页接收 ISO 拖拽，具体事件由 eventFilter 处理。
    page->setAcceptDrops(true);
    page->installEventFilter(this);
    auto *layout = new QVBoxLayout(page);

    m_diskTable = new QTableWidget(page);
    m_diskTable->setObjectName(QStringLiteral("diskTable"));
    m_diskTable->setAcceptDrops(false);
    m_diskTable->viewport()->setAcceptDrops(false);
    m_diskTable->setColumnCount(8);
    m_diskTable->setHorizontalHeaderLabels(
        {tr("设备"), tr("类型"), tr("总线"), tr("格式"), tr("容量"),
         tr("已用"), tr("discard"), tr("路径")});
    m_diskTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_diskTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_diskTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_diskTable->verticalHeader()->setVisible(false);
    m_diskTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_diskTable->horizontalHeader()->setSectionResizeMode(7, QHeaderView::Stretch);
    layout->addWidget(m_diskTable, 1);

    auto *buttons = new QHBoxLayout;
    auto *refresh = new QPushButton(tr("刷新"), page);
    m_resizeDiskButton = new QPushButton(tr("扩容…"), page);
    m_resizeDiskButton->setObjectName(QStringLiteral("resizeDisk"));
    m_migrateButton = new QPushButton(tr("迁移存储…"), page);
    m_migrateButton->setObjectName(QStringLiteral("migrateStorage"));
    m_addDiskButton = new QPushButton(tr("添加磁盘…"), page);
    m_addDiskButton->setObjectName(QStringLiteral("addDisk"));
    m_removeDiskButton = new QPushButton(tr("移除磁盘"), page);
    m_removeDiskButton->setObjectName(QStringLiteral("removeDisk"));
    m_ejectButton = new QPushButton(tr("弹出光驱"), page);
    m_ejectButton->setObjectName(QStringLiteral("ejectMedia"));
    m_insertButton = new QPushButton(tr("插入 ISO…"), page);
    m_insertButton->setObjectName(QStringLiteral("insertMedia"));
    m_exportButton = new QPushButton(tr("备份导出…"), page);
    m_exportButton->setObjectName(QStringLiteral("exportDisks"));
    buttons->addWidget(refresh);
    buttons->addWidget(m_resizeDiskButton);
    buttons->addWidget(m_migrateButton);
    buttons->addWidget(m_addDiskButton);
    buttons->addWidget(m_removeDiskButton);
    buttons->addWidget(m_ejectButton);
    buttons->addWidget(m_insertButton);
    buttons->addWidget(m_exportButton);
    buttons->addStretch();
    layout->addLayout(buttons);

    m_discardHint = new QLabel(page);
    m_discardHint->setWordWrap(true);
    layout->addWidget(m_discardHint);

    auto *guidance = new QLabel(
        tr("扩容后需在 guest 内扩展分区/文件系统：deepin 磁盘管理器、Windows 磁盘管理，"
           "或在 Linux 中执行 growpart + resize2fs/xfs_growfs。"),
        page);
    guidance->setWordWrap(true);
    layout->addWidget(guidance);

    connect(refresh, &QPushButton::clicked, this, &VmDetailPage::refreshRequested);
    connect(m_resizeDiskButton, &QPushButton::clicked, this, &VmDetailPage::resizeSelectedDisk);
    connect(m_migrateButton, &QPushButton::clicked, this, &VmDetailPage::migrateDisks);
    connect(m_addDiskButton, &QPushButton::clicked, this, &VmDetailPage::addDisk);
    connect(m_removeDiskButton, &QPushButton::clicked, this, &VmDetailPage::removeDisk);
    connect(m_ejectButton, &QPushButton::clicked, this, &VmDetailPage::ejectMedia);
    connect(m_insertButton, &QPushButton::clicked, this, &VmDetailPage::insertMedia);
    connect(m_exportButton, &QPushButton::clicked, this, &VmDetailPage::exportDisks);
    connect(m_diskTable, &QTableWidget::itemSelectionChanged,
            this, &VmDetailPage::updateDiskActions);
    return page;
}

QWidget *VmDetailPage::buildSnapshotTab()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);

    m_gateBanner = new QLabel(page);
    m_gateBanner->setObjectName(QStringLiteral("gateBanner"));
    m_gateBanner->setWordWrap(true);
    layout->addWidget(m_gateBanner);

    m_snapshotModel = new QStandardItemModel(this);
    m_snapshotModel->setHorizontalHeaderLabels(
        {tr("名称"), tr("创建时间"), tr("描述")});
    m_snapshotView = new QTreeView(page);
    m_snapshotView->setObjectName(QStringLiteral("snapshotTree"));
    m_snapshotView->setModel(m_snapshotModel);
    m_snapshotView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_snapshotView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_snapshotView->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_snapshotView->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_snapshotView->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    layout->addWidget(m_snapshotView, 1);

    auto *buttons = new QHBoxLayout;
    m_createSnapshot = new QPushButton(tr("创建快照"), page);
    m_createSnapshot->setObjectName(QStringLiteral("createSnapshot"));
    m_revertSnapshot = new QPushButton(tr("回滚"), page);
    m_deleteSnapshot = new QPushButton(tr("删除"), page);
    m_probeButton = new QPushButton(tr("检测快照能力"), page);
    m_probeButton->setObjectName(QStringLiteral("probeSnapshot"));
    buttons->addWidget(m_createSnapshot);
    buttons->addWidget(m_revertSnapshot);
    buttons->addWidget(m_deleteSnapshot);
    buttons->addWidget(m_probeButton);
    buttons->addStretch();
    layout->addLayout(buttons);

    m_snapshotHint = new QLabel(
        tr("提示：快照不是备份；快照链越深性能越差。cdrom/ISO 不参与快照。"), page);
    m_snapshotHint->setWordWrap(true);
    layout->addWidget(m_snapshotHint);

    connect(m_createSnapshot, &QPushButton::clicked, this, &VmDetailPage::createSnapshot);
    connect(m_revertSnapshot, &QPushButton::clicked, this, &VmDetailPage::revertSelectedSnapshot);
    connect(m_deleteSnapshot, &QPushButton::clicked, this, &VmDetailPage::deleteSelectedSnapshot);
    connect(m_probeButton, &QPushButton::clicked, this, &VmDetailPage::probeSnapshot);
    connect(m_snapshotView->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &VmDetailPage::updateSnapshotActions);

    return page;
}

QWidget *VmDetailPage::buildNetworkTab()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);

    auto *natTitle = new QLabel(tr("上网方式"), page);
    QFont natFont = natTitle->font();
    natFont.setBold(true);
    natTitle->setFont(natFont);
    layout->addWidget(natTitle);

    auto *natRow = new QHBoxLayout;
    m_natButton = new QPushButton(tr("一键接入 NAT（能上网，推荐）"), page);
    m_natButton->setObjectName(QStringLiteral("connectNat"));
    m_natStatus = new QLabel(tr("正在读取网络状态…"), page);
    m_natStatus->setObjectName(QStringLiteral("natStatus"));
    m_natStatus->setWordWrap(true);
    natRow->addWidget(m_natButton);
    natRow->addWidget(m_natStatus, 1);
    layout->addLayout(natRow);

    auto *hostOnlyRow = new QHBoxLayout;
    m_hostOnlyButton = new QPushButton(tr("接入仅主机（Host-Only，不能上外网）"), page);
    m_hostOnlyButton->setObjectName(QStringLiteral("connectHostOnly"));
    m_hostOnlyButton->setToolTip(
        tr("创建/复用 hostonly0 隔离网络：虚拟机可与本机互通，但无法访问外网。"));
    m_hostOnlyStatus = new QLabel(tr("正在读取网络状态…"), page);
    m_hostOnlyStatus->setObjectName(QStringLiteral("hostOnlyStatus"));
    m_hostOnlyStatus->setWordWrap(true);
    hostOnlyRow->addWidget(m_hostOnlyButton);
    hostOnlyRow->addWidget(m_hostOnlyStatus, 1);
    layout->addLayout(hostOnlyRow);

    auto *bridgeRow = new QHBoxLayout;
    m_bridgeButton = new QPushButton(tr("桥接（局域网可见）"), page);
    m_bridgeButton->setObjectName(QStringLiteral("bridgeButton"));
    m_bridgeButton->setEnabled(false);
    m_bridgeButton->setToolTip(tr("本机无有线物理网卡，桥接已移至二期"));
    auto *bridgeNote = new QLabel(
        tr("宿主仅有无线网卡，无法可靠桥接；桥接入口灰置，二期提供。"), page);
    bridgeNote->setWordWrap(true);
    bridgeRow->addWidget(m_bridgeButton);
    bridgeRow->addWidget(bridgeNote, 1);
    layout->addLayout(bridgeRow);

    m_ipLabel = new QLabel(tr("IP：-"), page);
    m_ipLabel->setObjectName(QStringLiteral("ipLabel"));
    m_ipLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_ipLabel);

    auto *note = new QLabel(tr("高级：网卡增删（一般无需修改）"), page);
    layout->addWidget(note);

    m_nicTable = new QTableWidget(page);
    m_nicTable->setObjectName(QStringLiteral("nicTable"));
    m_nicTable->setColumnCount(5);
    m_nicTable->setHorizontalHeaderLabels(
        {tr("MAC"), tr("型号"), tr("类型"), tr("来源"), tr("IP")});
    m_nicTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_nicTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_nicTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_nicTable->verticalHeader()->setVisible(false);
    m_nicTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_nicTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    layout->addWidget(m_nicTable, 1);

    auto *buttons = new QHBoxLayout;
    m_addNicButton = new QPushButton(tr("添加网卡…"), page);
    m_removeNicButton = new QPushButton(tr("移除网卡"), page);
    buttons->addWidget(m_addNicButton);
    buttons->addWidget(m_removeNicButton);
    buttons->addStretch();
    layout->addLayout(buttons);

    connect(m_natButton, &QPushButton::clicked, this, &VmDetailPage::connectNat);
    connect(m_hostOnlyButton, &QPushButton::clicked, this, &VmDetailPage::connectHostOnly);
    connect(m_addNicButton, &QPushButton::clicked, this, &VmDetailPage::addNic);
    connect(m_removeNicButton, &QPushButton::clicked, this, &VmDetailPage::removeNic);
    connect(m_nicTable, &QTableWidget::itemSelectionChanged,
            this, &VmDetailPage::updateNicActions);
    return page;
}

QWidget *VmDetailPage::buildBootTab()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);

    m_bootList = new QListWidget(page);
    m_bootList->setObjectName(QStringLiteral("bootList"));
    layout->addWidget(m_bootList, 1);

    auto *orderButtons = new QHBoxLayout;
    auto *up = new QPushButton(tr("上移"), page);
    auto *down = new QPushButton(tr("下移"), page);
    m_applyBootButton = new QPushButton(tr("保存引导顺序（重启后生效）"), page);
    orderButtons->addWidget(up);
    orderButtons->addWidget(down);
    orderButtons->addWidget(m_applyBootButton);
    orderButtons->addStretch();
    layout->addLayout(orderButtons);

    m_autostartCheck = new QCheckBox(tr("开机自启（立即生效）"), page);
    m_autostartCheck->setObjectName(QStringLiteral("autostart"));
    layout->addWidget(m_autostartCheck);

    auto *note = new QLabel(
        tr("引导顺序为冷修改，保存后需重启虚拟机生效；自启开关立即写入。"), page);
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addStretch();

    connect(up, &QPushButton::clicked, this, [this] {
        const int row = m_bootList->currentRow();
        if (row <= 0)
            return;
        m_bootList->insertItem(row - 1, m_bootList->takeItem(row));
        m_bootList->setCurrentRow(row - 1);
    });
    connect(down, &QPushButton::clicked, this, [this] {
        const int row = m_bootList->currentRow();
        if (row < 0 || row >= m_bootList->count() - 1)
            return;
        m_bootList->insertItem(row + 1, m_bootList->takeItem(row));
        m_bootList->setCurrentRow(row + 1);
    });
    connect(m_applyBootButton, &QPushButton::clicked, this, &VmDetailPage::applyBootOrder);
    connect(m_autostartCheck, &QCheckBox::toggled, this, &VmDetailPage::toggleAutostart);
    return page;
}

QWidget *VmDetailPage::buildDisplayTab()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    auto *form = new QFormLayout;

    m_videoCombo = new QComboBox(page);
    m_videoCombo->setObjectName(QStringLiteral("videoCombo"));
    for (const QString &model : vmconfiglogic::videoModels())
        m_videoCombo->addItem(model);
    m_spiceInfo = new QLabel(QStringLiteral("-"), page);
    m_spiceInfo->setWordWrap(true);
    form->addRow(tr("显卡型号"), m_videoCombo);
    form->addRow(tr("SPICE"), m_spiceInfo);
    layout->addLayout(form);

    m_applyVideoButton = new QPushButton(tr("保存显卡（重启后生效）"), page);
    m_openDisplayButton = new QPushButton(tr("打开显示"), page);
    m_openDisplayButton->setObjectName(QStringLiteral("openDisplay"));
    auto *actions = new QHBoxLayout;
    actions->addWidget(m_openDisplayButton);
    actions->addWidget(m_applyVideoButton);
    actions->addStretch();
    layout->addLayout(actions);

    auto *guidance = new QLabel(
        tr("剪贴板、自动分辨率与声音需要 guest 内安装 vdagent（Linux）或 virtio-win 工具"
           "（Windows）；宿主侧通道已在模板中内置。"),
        page);
    guidance->setWordWrap(true);
    layout->addWidget(guidance);
    layout->addStretch();

    connect(m_applyVideoButton, &QPushButton::clicked, this, &VmDetailPage::applyVideo);
    connect(m_openDisplayButton, &QPushButton::clicked, this, &VmDetailPage::openDisplay);
    return page;
}

void VmDetailPage::setDetail(const QString &name, const libvirtdata::DomainDetail &detail)
{
    if (name != m_domainName)
        return;

    m_detail = detail;
    m_detailLoaded = true;
    m_stateLabel->setText(vmstate::text(detail.state));
    m_firmwareValue->setText(firmwareText(detail.uefi));
    m_noteValue->setText(detail.note.isEmpty() ? tr("（无）") : detail.note);

    m_diskTable->setRowCount(detail.disks.size());
    bool anyDiscard = false;
    bool qcow2WithoutDiscard = false;
    for (int row = 0; row < detail.disks.size(); ++row) {
        const libvirtdata::DiskInfo &disk = detail.disks.at(row);
        const QString kind = disk.device == QLatin1String("cdrom") ? tr("光驱") : tr("磁盘");
        const QString discard = disk.device == QLatin1String("disk")
            ? (disk.discard ? tr("已启用") : tr("未启用"))
            : QStringLiteral("-");
        const QStringList cells{
            disk.target,
            kind,
            disk.bus,
            disk.format,
            QStringLiteral("%1 GiB").arg(disk.capacityGiB),
            QStringLiteral("%1 GiB").arg(disk.allocationGiB),
            discard,
            disk.path,
        };
        for (int column = 0; column < cells.size(); ++column) {
            auto *item = new QTableWidgetItem(cells.at(column));
            item->setData(Qt::UserRole, row);
            m_diskTable->setItem(row, column, item);
        }
        if (disk.device == QLatin1String("disk")) {
            anyDiscard = anyDiscard || disk.discard;
            if (disk.format == QLatin1String("qcow2") && !disk.discard)
                qcow2WithoutDiscard = true;
        }
    }

    if (qcow2WithoutDiscard) {
        m_discardHint->setText(
            tr("部分 qcow2 磁盘未启用 discard=unmap，guest 内 fstrim 无法回收宿主空间；"
               "需要回收时请重建磁盘（后续批次提供）。"));
        m_discardHint->setStyleSheet(QStringLiteral("color: #d9534f;"));
    } else if (anyDiscard) {
        m_discardHint->setText(
            tr("qcow2 磁盘已启用 discard=unmap：guest 内执行 fstrim 后，宿主实际占用可下降。"));
        m_discardHint->setStyleSheet(QString());
    } else {
        m_discardHint->setText(tr("未发现可展示的磁盘设备。"));
        m_discardHint->setStyleSheet(QString());
    }
    updateDiskActions();

    // 网络网卡列表
    m_nicTable->setRowCount(detail.nics.size());
    for (int row = 0; row < detail.nics.size(); ++row) {
        const libvirtdata::NicInfo &nic = detail.nics.at(row);
        const QStringList cells{nic.mac, nic.model, nic.type, nic.source, nic.ip};
        for (int column = 0; column < cells.size(); ++column) {
            auto *item = new QTableWidgetItem(cells.at(column));
            item->setData(Qt::UserRole, nic.mac);
            m_nicTable->setItem(row, column, item);
        }
    }
    updateNicActions();

    bool natConnected = false;
    bool hostOnlyConnected = false;
    for (const libvirtdata::NicInfo &nic : detail.nics) {
        if (nic.type != QLatin1String("network"))
            continue;
        if (nic.source == QLatin1String("default"))
            natConnected = true;
        else if (nic.source == QLatin1String("hostonly0"))
            hostOnlyConnected = true;
    }
    m_natStatus->setText(natConnected ? tr("已接入 default NAT 网络（可上外网）")
                                      : tr("未接入 default NAT 网络"));
    m_natStatus->setStyleSheet(natConnected ? QStringLiteral("color: #2e7d32;")
                                            : QString());
    m_hostOnlyStatus->setText(
        hostOnlyConnected ? tr("已接入仅主机网络 hostonly0（与宿主互通，不能上外网）")
                          : tr("未接入仅主机网络"));
    m_hostOnlyStatus->setStyleSheet(hostOnlyConnected ? QStringLiteral("color: #2e7d32;")
                                                      : QString());

    // 逐网卡展示租约 IP；无租约时区分「未运行」与「运行中未获取」。
    QStringList ipParts;
    for (const libvirtdata::NicInfo &nic : detail.nics) {
        if (!nic.ip.isEmpty())
            ipParts << tr("%1：%2").arg(nic.source, nic.ip);
    }
    if (!ipParts.isEmpty()) {
        m_ipLabel->setText(tr("IP：%1").arg(ipParts.join(tr("；"))));
    } else if (detail.ip.isEmpty()) {
        const bool running = detail.state == vmstate::PowerState::Running
                             || detail.state == vmstate::PowerState::Paused;
        m_ipLabel->setText(running ? tr("IP：未获取（等待 DHCP 租约）")
                                   : tr("IP：虚拟机未运行"));
    } else {
        m_ipLabel->setText(tr("IP：%1").arg(detail.ip));
    }

    // 引导顺序与自启
    m_bootList->clear();
    QStringList order = detail.bootOrder;
    if (order.isEmpty())
        order << QStringLiteral("hd");
    for (const QString &device : order) {
        auto *item = new QListWidgetItem(bootDeviceText(device));
        item->setData(Qt::UserRole, device);
        m_bootList->addItem(item);
    }
    {
        const QSignalBlocker blocker(m_autostartCheck);
        m_autostartCheck->setChecked(detail.autostart);
    }

    // 显示
    if (!detail.videoModel.isEmpty()) {
        int index = m_videoCombo->findText(detail.videoModel);
        if (index < 0) {
            m_videoCombo->addItem(detail.videoModel);
            index = m_videoCombo->count() - 1;
        }
        m_videoCombo->setCurrentIndex(index);
    }
    m_spiceInfo->setText(
        detail.spice
            ? tr("已启用 SPICE：监听 %1，端口 %2")
                  .arg(detail.spiceListen.isEmpty() ? QStringLiteral("127.0.0.1")
                                                    : detail.spiceListen)
                  .arg(detail.spicePort)
            : tr("未配置 SPICE"));

    refreshComputeInputs();
    updateGating();
    updateSnapshotActions();
}

void VmDetailPage::setSnapshots(const QString &name,
                                const QVector<libvirtdata::SnapshotInfo> &snapshots)
{
    if (name != m_domainName)
        return;
    m_snapshots = snapshots;
    rebuildSnapshotTree();
    updateSnapshotActions();
}

void VmDetailPage::showResult(bool ok, const QString &message)
{
    if (m_progress) {
        m_progress->close();
        m_progress->deleteLater();
        m_progress = nullptr;
    }
    if (m_probePending) {
        m_probePending = false;
        m_probeAllowed = ok;
        m_probeDenied = !ok;
        m_probeReason = message;
        updateGating();
        updateSnapshotActions();
    }
    m_status->setText(message);
    m_status->setStyleSheet(ok ? QStringLiteral("color: #2e7d32;")
                               : QStringLiteral("color: #d9534f;"));
    if (ok) {
        m_status->setToolTip(QString());
    } else {
        const errorl10n::Result translated = errorl10n::translate(message);
        m_status->setText(translated.message);
        m_status->setToolTip(translated.mapped && translated.detail != translated.message
                                 ? tr("原文：%1").arg(translated.detail)
                                 : QString());
    }
    if (ok && m_pendingApply) {
        m_transaction.markApplied();
        m_pendingApply = false;
    } else if (!ok) {
        m_pendingApply = false;
    }
    updateTransactionUi();
    if (ok)
        emit refreshRequested();
}

void VmDetailPage::setPools(const QVector<libvirtdata::PoolDetail> &pools)
{
    m_pools = pools;
    updateDiskActions();
}

void VmDetailPage::showCopyProgress(int percent, const QString &message)
{
    if (!m_progress)
        return;
    m_progress->setValue(qBound(0, percent, 100));
    if (!message.isEmpty())
        m_progress->setLabelText(message);
}

void VmDetailPage::beginCopy(const QString &label)
{
    if (m_progress) {
        m_progress->close();
        m_progress->deleteLater();
    }
    auto *dialog = new QProgressDialog(label, tr("取消"), 0, 100, this);
    dialog->setWindowTitle(label);
    dialog->setWindowModality(Qt::WindowModal);
    dialog->setMinimumDuration(0);
    dialog->setAutoClose(false);
    dialog->setAutoReset(false);
    connect(dialog, &QProgressDialog::canceled, this, [this] {
        if (m_service)
            m_service->cancelCopy();
    });
    m_progress = dialog;
    dialog->show();
}

void VmDetailPage::showReadError(const QString &target, const QString &message)
{
    m_status->setText(tr("%1读取失败：%2").arg(target, message));
    m_status->setStyleSheet(QStringLiteral("color: #d9534f;"));
}

void VmDetailPage::updateGating()
{
    capability::SnapshotFacts facts;
    facts.firmware = m_detail.uefi ? capability::FirmwareKind::UefiPflash
                                   : capability::FirmwareKind::Bios;
    facts.state = gateState(m_detail.state);
    facts.hasRawDisk = m_detail.hasRawDisk;
    facts.hasHostdev = m_detail.hasHostdev;
    m_capability = capability::snapshotCapability(facts);

    if (m_probeDenied) {
        m_capability.allowed = false;
        m_capability.needShutdown = false;
        m_capability.reason =
            tr("运行时探测未通过：%1").arg(m_probeReason);
        m_capability.source = capability::GateSource::RuntimeProbe;
    } else if (m_probeAllowed) {
        m_capability.allowed = true;
        m_capability.needShutdown = false;
        m_capability.reason.clear();
        m_capability.source = capability::GateSource::RuntimeProbe;
    }

    if (m_capability.allowed) {
        m_gateBanner->setText(
            m_capability.source == capability::GateSource::RuntimeProbe
                ? tr("快照可用（运行时探测通过）。")
                : tr("快照可用（判定来源：静态能力表，未做实例探测）。"));
        m_gateBanner->setStyleSheet(QString());
    } else {
        m_gateBanner->setText(tr("快照不可用：%1").arg(m_capability.reason));
        m_gateBanner->setStyleSheet(QStringLiteral("color: #d9534f;"));
    }
}

void VmDetailPage::rebuildSnapshotTree()
{
    m_snapshotModel->removeRows(0, m_snapshotModel->rowCount());
    m_tree = snapshotlogic::buildTree(m_snapshots);

    std::function<void(QStandardItem *, const snapshotlogic::Node &)> append =
        [&](QStandardItem *parent, const snapshotlogic::Node &node) {
            auto *nameItem = new QStandardItem(
                node.info.current
                    ? tr("%1（当前）").arg(node.info.name)
                    : node.info.name);
            nameItem->setData(node.info.name, Qt::UserRole);
            auto *timeItem = new QStandardItem(
                node.info.createdAt.isValid()
                    ? node.info.createdAt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                    : QString());
            auto *descItem = new QStandardItem(node.info.description);
            if (parent)
                parent->appendRow({nameItem, timeItem, descItem});
            else
                m_snapshotModel->appendRow({nameItem, timeItem, descItem});
            for (const snapshotlogic::Node &child : node.children)
                append(nameItem, child);
        };

    for (const snapshotlogic::Node &node : m_tree)
        append(nullptr, node);

    m_snapshotView->expandAll();
}

const libvirtdata::SnapshotInfo *VmDetailPage::snapshotInfo(const QString &name) const
{
    for (const libvirtdata::SnapshotInfo &info : m_snapshots) {
        if (info.name == name)
            return &info;
    }
    return nullptr;
}

QString VmDetailPage::selectedSnapshotName() const
{
    if (!m_snapshotView->selectionModel())
        return QString();
    const QModelIndexList rows = m_snapshotView->selectionModel()->selectedRows(0);
    if (rows.size() != 1)
        return QString();
    return rows.first().data(Qt::UserRole).toString();
}

int VmDetailPage::directChildCount(const QString &name) const
{
    std::function<int(const QVector<snapshotlogic::Node> &)> count =
        [&](const QVector<snapshotlogic::Node> &nodes) -> int {
        for (const snapshotlogic::Node &node : nodes) {
            if (node.info.name == name)
                return node.children.size();
            const int found = count(node.children);
            if (found >= 0)
                return found;
        }
        return -1;
    };
    return qMax(0, count(m_tree));
}

void VmDetailPage::updateSnapshotActions()
{
    const bool createAllowed = m_detailLoaded && m_capability.allowed;
    m_createSnapshot->setEnabled(createAllowed);
    const bool hasSelection = !selectedSnapshotName().isEmpty();
    m_revertSnapshot->setEnabled(createAllowed && hasSelection);
    m_deleteSnapshot->setEnabled(m_detailLoaded && hasSelection);
    if (m_probeButton) {
        const bool shutoff = m_detail.state == vmstate::PowerState::Shutoff;
        m_probeButton->setEnabled(m_detailLoaded && shutoff && !m_probePending);
        m_probeButton->setToolTip(shutoff ? QString() : tr("请先关机再检测快照能力"));
    }
}

void VmDetailPage::createSnapshot()
{
    if (!m_detailLoaded || !m_capability.allowed)
        return;

    QStringList existing;
    for (const libvirtdata::SnapshotInfo &info : m_snapshots)
        existing << info.name;

    QDialog dialog(this);
    dialog.setWindowTitle(tr("创建快照"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *nameEdit = new QLineEdit(&dialog);
    nameEdit->setText(QStringLiteral("snapshot-%1")
                          .arg(QDateTime::currentDateTime().toString(
                              QStringLiteral("yyyyMMdd-HHmmss"))));
    auto *descriptionEdit = new QLineEdit(&dialog);
    auto *memoryCheck = new QCheckBox(tr("包含内存状态（运行中）"), &dialog);
    const bool running = m_detail.state == vmstate::PowerState::Running;
    memoryCheck->setChecked(running && !m_detail.uefi);
    memoryCheck->setEnabled(running && !m_detail.uefi);

    form->addRow(tr("名称"), nameEdit);
    form->addRow(tr("描述"), descriptionEdit);
    form->addRow(QString(), memoryCheck);
    layout->addLayout(form);

    auto *warning = new QLabel(
        running && !m_detail.uefi
            ? tr("运行中创建含内存快照会让虚拟机短暂暂停数秒至数十秒。")
            : QString(),
        &dialog);
    warning->setWordWrap(true);
    layout->addWidget(warning);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted)
        return;

    const QString problem = snapshotlogic::nameError(nameEdit->text(), existing);
    if (!problem.isEmpty()) {
        QMessageBox::warning(this, tr("创建快照"), problem);
        return;
    }

    m_service->createSnapshot(m_domainName, nameEdit->text().trimmed(),
                              descriptionEdit->text(), memoryCheck->isChecked());
}

void VmDetailPage::revertSelectedSnapshot()
{
    const QString name = selectedSnapshotName();
    const libvirtdata::SnapshotInfo *info = snapshotInfo(name);
    if (!info)
        return;

    const bool active = m_detail.state == vmstate::PowerState::Running
                        || m_detail.state == vmstate::PowerState::Paused;
    if (QMessageBox::warning(this, tr("回滚快照"),
                             snapshotlogic::revertWarning(info->includesMemory, active),
                             QMessageBox::Yes | QMessageBox::No)
        == QMessageBox::Yes) {
        m_service->revertSnapshot(m_domainName, name);
    }
}

void VmDetailPage::deleteSelectedSnapshot()
{
    const QString name = selectedSnapshotName();
    const libvirtdata::SnapshotInfo *info = snapshotInfo(name);
    if (!info)
        return;

    if (QMessageBox::warning(
            this, tr("删除快照"),
            snapshotlogic::deleteWarning(*info, directChildCount(name)),
            QMessageBox::Yes | QMessageBox::No)
        == QMessageBox::Yes) {
        m_service->deleteSnapshot(m_domainName, name, false);
    }
}

const libvirtdata::DiskInfo *VmDetailPage::selectedDisk() const
{
    if (!m_diskTable)
        return nullptr;
    const int row = m_diskTable->currentRow();
    if (row < 0 || row >= m_detail.disks.size())
        return nullptr;
    return &m_detail.disks.at(row);
}

void VmDetailPage::updateDiskActions()
{
    const bool shutoff = m_detail.state == vmstate::PowerState::Shutoff;
    const bool hasPools = !m_pools.isEmpty();
    if (m_migrateButton) {
        const bool enabled = m_detailLoaded && shutoff && hasPools;
        m_migrateButton->setEnabled(enabled);
        m_migrateButton->setToolTip(
            shutoff ? QString() : tr("请先关机再迁移存储位置"));
    }
    if (m_cloneButton) {
        m_cloneButton->setEnabled(m_detailLoaded && shutoff && hasPools);
        m_cloneButton->setToolTip(shutoff ? QString() : tr("请先关机再克隆"));
    }
    if (m_exportButton) {
        m_exportButton->setEnabled(m_detailLoaded && shutoff);
        m_exportButton->setToolTip(shutoff ? QString() : tr("请先关机再备份导出"));
    }

    const libvirtdata::DiskInfo *disk = selectedDisk();
    const bool usable = m_detailLoaded && disk
                        && disk->device == QLatin1String("disk")
                        && !disk->path.isEmpty();
    const bool cdrom = m_detailLoaded && disk
                       && disk->device == QLatin1String("cdrom");
    if (m_addDiskButton) {
        m_addDiskButton->setEnabled(m_detailLoaded && hasPools);
        m_addDiskButton->setToolTip(hasPools ? QString() : tr("没有可用存储池"));
    }
    if (m_removeDiskButton)
        m_removeDiskButton->setEnabled(usable);
    if (m_ejectButton)
        m_ejectButton->setEnabled(cdrom);
    if (m_insertButton)
        m_insertButton->setEnabled(cdrom);
    if (!m_resizeDiskButton)
        return;

    if (!usable) {
        m_resizeDiskButton->setEnabled(false);
        m_resizeDiskButton->setToolTip(tr("请选择一个本地磁盘"));
        return;
    }

    // 含内部快照时预先禁用并说明，而不是点开后才报错。
    const capability::ResizeRule gate =
        capability::resizeRule(m_detail.snapshotCount, disk->capacityGiB, disk->capacityGiB + 1);
    m_resizeDiskButton->setEnabled(gate.allowed);
    m_resizeDiskButton->setToolTip(gate.allowed ? QString() : gate.reason);
}

void VmDetailPage::cloneDomain()
{
    if (!m_detailLoaded)
        return;
    if (m_detail.state != vmstate::PowerState::Shutoff) {
        QMessageBox::warning(this, tr("克隆"), tr("请先关机再克隆。"));
        return;
    }

    const qint64 required = domaincopy::requiredGiB(m_detail.disks);
    QVector<libvirtdata::PoolDetail> usable;
    for (const libvirtdata::PoolDetail &pool : m_pools) {
        if (pool.availableGiB >= required)
            usable << pool;
    }
    if (usable.isEmpty()) {
        QMessageBox::warning(
            this, tr("克隆"),
            tr("没有满足空间要求的目标池（需要约 %1 GiB）。").arg(required));
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("克隆虚拟机"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *nameEdit = new QLineEdit(QStringLiteral("%1-clone").arg(m_domainName), &dialog);
    auto *poolCombo = new QComboBox(&dialog);
    for (const libvirtdata::PoolDetail &pool : usable) {
        poolCombo->addItem(tr("%1（可用 %2 GiB）").arg(pool.name).arg(pool.availableGiB),
                           pool.name);
    }
    form->addRow(tr("新名称"), nameEdit);
    form->addRow(tr("目标存储池"), poolCombo);
    auto *linked = new QCheckBox(tr("链接克隆（快速，不复制磁盘）"), &dialog);
    form->addRow(QString(), linked);
    layout->addLayout(form);
    auto *note = new QLabel(
        tr("克隆会完整复制磁盘（保留内部快照），新域使用新 UUID、MAC 与磁盘路径；"
           "克隆后需手动开机。"),
        &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    connect(linked, &QCheckBox::toggled, note, [this, note](bool on) {
        note->setText(on ? clonelogic::dependencyNote(m_domainName)
                         : tr("克隆会完整复制磁盘（保留内部快照），新域使用新 UUID、MAC "
                              "与磁盘路径；克隆后需手动开机。"));
    });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted)
        return;

    const QString newName = nameEdit->text().trimmed();
    const QString problem = domaincopy::nameError(newName, QStringList{m_domainName});
    if (!problem.isEmpty()) {
        QMessageBox::warning(this, tr("克隆"), problem);
        return;
    }

    if (linked->isChecked()) {
        beginCopy(tr("正在创建链接克隆…"));
        m_service->cloneDomainLinked(m_domainName, newName,
                                     poolCombo->currentData().toString());
        return;
    }

    beginCopy(tr("正在克隆…"));
    m_service->cloneDomain(m_domainName, newName, poolCombo->currentData().toString());
}

void VmDetailPage::migrateDisks()
{
    if (!m_detailLoaded)
        return;
    if (m_detail.state != vmstate::PowerState::Shutoff) {
        QMessageBox::warning(this, tr("迁移存储"), tr("请先关机再迁移存储位置。"));
        return;
    }

    const qint64 required = domaincopy::requiredGiB(m_detail.disks);
    QVector<libvirtdata::PoolDetail> usable;
    for (const libvirtdata::PoolDetail &pool : m_pools) {
        bool sourcePool = false;
        for (const libvirtdata::DiskInfo &disk : m_detail.disks) {
            if (!disk.path.isEmpty() && disk.path.startsWith(pool.path + QLatin1Char('/')))
                sourcePool = true;
        }
        if (!sourcePool && pool.availableGiB >= required)
            usable << pool;
    }
    if (usable.isEmpty()) {
        QMessageBox::warning(
            this, tr("迁移存储"),
            tr("没有可用的目标池（需要约 %1 GiB，且不能是当前磁盘所在池）。").arg(required));
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("迁移存储位置"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *poolCombo = new QComboBox(&dialog);
    for (const libvirtdata::PoolDetail &pool : usable) {
        poolCombo->addItem(tr("%1（可用 %2 GiB）").arg(pool.name).arg(pool.availableGiB),
                           pool.name);
    }
    auto *deleteOld = new QCheckBox(tr("迁移成功后删除旧卷"), &dialog);
    form->addRow(tr("目标存储池"), poolCombo);
    form->addRow(QString(), deleteOld);
    layout->addLayout(form);
    auto *note = new QLabel(
        tr("迁移采用字节级复制，qcow2 内部快照会保留；复制完成后更新虚拟机配置。"),
        &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted)
        return;

    beginCopy(tr("正在迁移存储…"));
    m_service->migrateDisks(m_domainName, poolCombo->currentData().toString(),
                            deleteOld->isChecked());
}

void VmDetailPage::updateTransactionUi()
{
    if (!m_applyButton || !m_revertButton || !m_previewLabel)
        return;
    const bool dirty = m_transaction.isDirty();
    const bool running = m_detail.state == vmstate::PowerState::Running;
    m_applyButton->setEnabled(dirty);
    m_revertButton->setEnabled(dirty);
    m_applyButton->setText(running ? tr("保存并重启") : tr("保存"));
    m_previewLabel->setText(dirty ? m_transaction.previewText() : tr("无未应用修改"));
}

void VmDetailPage::refreshComputeInputs()
{
    if (!m_vcpuSpin || !m_memorySpin)
        return;

    const QSignalBlocker vcpuBlocker(m_vcpuSpin);
    const QSignalBlocker memoryBlocker(m_memorySpin);
    const int vcpu = qMax(1, m_detail.vcpu);
    const int memory = qMax(256, m_detail.memoryMiB);
    m_vcpuSpin->setValue(vcpu);
    m_memorySpin->setValue(memory);

    m_transaction.setApplied(QStringLiteral("vcpu"), tr("CPU 核心数"),
                             QString::number(vcpu));
    m_transaction.setApplied(QStringLiteral("memory"), tr("内存"), QString::number(memory));

    if (m_computeHint) {
        m_computeHint->setText(
            m_detail.state == vmstate::PowerState::Running
                ? tr("冷修改：保存后需重启生效；多项修改会合并为一次保存。")
                : tr("虚拟机未运行：保存后下次开机生效。"));
    }
    updateTransactionUi();
}

void VmDetailPage::applyPending()
{
    if (!m_transaction.isDirty())
        return;

    const int vcpu = m_transaction.pendingValue(QStringLiteral("vcpu")).toInt();
    const int memory = m_transaction.pendingValue(QStringLiteral("memory")).toInt();
    const QString problem =
        vmconfiglogic::computeError(vcpu, memory, QThread::idealThreadCount(),
                                    hostMemoryMiB());
    if (!problem.isEmpty()) {
        QMessageBox::warning(this, tr("计算配置"), problem);
        return;
    }

    const bool reboot = m_detail.state == vmstate::PowerState::Running;
    if (reboot) {
        if (QMessageBox::question(
                this, tr("保存并重启"),
                tr("运行中的修改需要重启虚拟机才能生效，现在保存并重启？"),
                QMessageBox::Yes | QMessageBox::No)
            != QMessageBox::Yes) {
            return;
        }
    }

    m_pendingApply = true;
    m_service->applyComputeConfig(m_domainName, vcpu, memory, reboot);
}

void VmDetailPage::revertPending()
{
    m_transaction.revert();
    refreshComputeInputs();
    updateTransactionUi();
}

void VmDetailPage::applyBootOrder()
{
    if (!m_detailLoaded)
        return;
    QStringList devices;
    for (int i = 0; i < m_bootList->count(); ++i)
        devices << m_bootList->item(i)->data(Qt::UserRole).toString();

    const QString problem = vmconfiglogic::bootOrderError(devices);
    if (!problem.isEmpty()) {
        QMessageBox::warning(this, tr("引导顺序"), problem);
        return;
    }
    m_service->setBootOrder(m_domainName, devices);
}

void VmDetailPage::toggleAutostart(bool enabled)
{
    if (!m_detailLoaded)
        return;
    m_service->setAutostart(m_domainName, enabled);
}

const libvirtdata::NicInfo *VmDetailPage::selectedNic() const
{
    if (!m_nicTable)
        return nullptr;
    const int row = m_nicTable->currentRow();
    if (row < 0 || row >= m_detail.nics.size())
        return nullptr;
    return &m_detail.nics.at(row);
}

void VmDetailPage::updateNicActions()
{
    if (m_addNicButton)
        m_addNicButton->setEnabled(m_detailLoaded);
    if (m_removeNicButton)
        m_removeNicButton->setEnabled(selectedNic() != nullptr);
}

void VmDetailPage::connectNat()
{
    if (!m_detailLoaded)
        return;
    m_service->connectNat(m_domainName);
}

void VmDetailPage::connectHostOnly()
{
    if (!m_detailLoaded)
        return;
    m_service->connectHostOnly(m_domainName);
}

void VmDetailPage::addNic()
{
    if (!m_detailLoaded)
        return;

    QDialog dialog(this);
    dialog.setWindowTitle(tr("添加网卡"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *modelCombo = new QComboBox(&dialog);
    for (const QString &model : vmconfiglogic::nicModels())
        modelCombo->addItem(model);
    auto *macEdit = new QLineEdit(&dialog);
    macEdit->setPlaceholderText(tr("留空自动生成"));
    auto *networkEdit = new QLineEdit(QStringLiteral("default"), &dialog);
    form->addRow(tr("型号"), modelCombo);
    form->addRow(tr("MAC"), macEdit);
    form->addRow(tr("网络"), networkEdit);
    layout->addLayout(form);
    auto *note = new QLabel(
        tr("网络可填 default（NAT，能上外网）或 hostonly0（仅主机，不能上外网）。"),
        &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted)
        return;

    const QString model = modelCombo->currentText();
    const QString mac = macEdit->text().trimmed();
    const QString network = networkEdit->text().trimmed();
    const QString problem = vmconfiglogic::nicError(m_detail.nics.size(), model, mac);
    if (!problem.isEmpty()) {
        QMessageBox::warning(this, tr("添加网卡"), problem);
        return;
    }
    if (network.isEmpty()) {
        QMessageBox::warning(this, tr("添加网卡"), tr("网络不能为空"));
        return;
    }

    m_service->addNic(m_domainName, model, mac, network);
}

void VmDetailPage::removeNic()
{
    const libvirtdata::NicInfo *nic = selectedNic();
    if (!nic)
        return;
    if (QMessageBox::question(
            this, tr("移除网卡"),
            tr("确定移除网卡 %1？运行中的虚拟机会立即断开该网卡。").arg(nic->mac),
            QMessageBox::Yes | QMessageBox::No)
        == QMessageBox::Yes) {
        m_service->removeNic(m_domainName, nic->mac);
    }
}

void VmDetailPage::applyVideo()
{
    if (!m_detailLoaded)
        return;
    const QString model = m_videoCombo->currentText();
    if (model == m_detail.videoModel) {
        QMessageBox::information(this, tr("显示"), tr("显卡型号未变化。"));
        return;
    }
    if (QMessageBox::question(
            this, tr("保存显卡"),
            tr("显卡修改需要重启虚拟机才能生效，现在保存？"),
            QMessageBox::Yes | QMessageBox::No)
        != QMessageBox::Yes) {
        return;
    }
    m_service->setVideoModel(m_domainName, model);
}

void VmDetailPage::addDisk()
{
    if (!m_detailLoaded || m_pools.isEmpty())
        return;

    QDialog dialog(this);
    dialog.setWindowTitle(tr("添加磁盘"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *poolCombo = new QComboBox(&dialog);
    for (const libvirtdata::PoolDetail &pool : m_pools) {
        poolCombo->addItem(tr("%1（可用 %2 GiB）").arg(pool.name).arg(pool.availableGiB),
                           pool.name);
    }
    auto *sizeSpin = new QSpinBox(&dialog);
    sizeSpin->setRange(1, 1024);
    sizeSpin->setValue(32);
    sizeSpin->setSuffix(tr(" GiB"));
    form->addRow(tr("存储池"), poolCombo);
    form->addRow(tr("容量"), sizeSpin);
    layout->addLayout(form);
    auto *note = new QLabel(
        tr("后台自动创建 qcow2 卷（discard=unmap）并以 virtio 挂载；运行中立即生效。"),
        &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted)
        return;
    m_service->addDisk(m_domainName, poolCombo->currentData().toString(), sizeSpin->value());
}

void VmDetailPage::removeDisk()
{
    const libvirtdata::DiskInfo *disk = selectedDisk();
    if (!disk || disk->device != QLatin1String("disk"))
        return;

    QDialog dialog(this);
    dialog.setWindowTitle(tr("移除磁盘"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *label = new QLabel(
        tr("确定移除磁盘 %1（%2）？").arg(disk->target, disk->path), &dialog);
    label->setWordWrap(true);
    layout->addWidget(label);
    auto *deleteVolume = new QCheckBox(tr("同时删除磁盘卷（不可恢复）"), &dialog);
    layout->addWidget(deleteVolume);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
        return;

    m_service->removeDisk(m_domainName, disk->target, deleteVolume->isChecked());
}

void VmDetailPage::ejectMedia()
{
    const libvirtdata::DiskInfo *disk = selectedDisk();
    if (!disk || disk->device != QLatin1String("cdrom"))
        return;
    if (QMessageBox::question(this, tr("弹出光驱"),
                              tr("确定弹出光驱中的 ISO？"), QMessageBox::Yes | QMessageBox::No)
        == QMessageBox::Yes) {
        m_service->ejectMedia(m_domainName);
    }
}

void VmDetailPage::insertMedia()
{
    const libvirtdata::DiskInfo *disk = selectedDisk();
    if (!disk || disk->device != QLatin1String("cdrom"))
        return;
    const QString iso = QFileDialog::getOpenFileName(
        this, tr("选择 ISO"), QString(), tr("ISO 镜像 (*.iso);;所有文件 (*)"));
    if (!iso.isEmpty())
        m_service->changeMedia(m_domainName, iso);
}

bool VmDetailPage::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_diskPage)
        return QWidget::eventFilter(watched, event);

    switch (event->type()) {
    case QEvent::DragEnter:
    case QEvent::DragMove: {
        auto *drag = static_cast<QDragMoveEvent *>(event);
        if (wizardlogic::dropIsoError(drag->mimeData()->urls()).isEmpty())
            drag->acceptProposedAction();
        else
            drag->ignore();
        return true;
    }
    case QEvent::Drop: {
        auto *drop = static_cast<QDropEvent *>(event);
        const QList<QUrl> urls = drop->mimeData()->urls();
        const QString problem = wizardlogic::dropIsoError(urls);
        if (!problem.isEmpty()) {
            showResult(false, problem);
            drop->ignore();
            return true;
        }
        drop->acceptProposedAction();
        mountDroppedIso(urls.first().toLocalFile());
        return true;
    }
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

void VmDetailPage::mountDroppedIso(const QString &path)
{
    if (!m_service)
        return;
    if (!m_detailLoaded) {
        showResult(false, tr("虚拟机信息还没加载完，请稍后重试。"));
        return;
    }

    bool hasCdrom = false;
    for (const libvirtdata::DiskInfo &disk : m_detail.disks) {
        if (disk.device == QLatin1String("cdrom")) {
            hasCdrom = true;
            break;
        }
    }
    if (!hasCdrom) {
        showResult(false, tr("当前虚拟机没有光驱，请先在创建向导中添加光驱。"));
        return;
    }

    if (!wizardlogic::needsImportForQemu(path)) {
        m_service->changeMedia(m_domainName, path);
        return;
    }

    const QString pool = dropImportPool();
    if (pool.isEmpty()) {
        showResult(false,
                   tr("没有可用的存储池，无法导入私有权限的 ISO。请先在「存储池」页创建目录池。"));
        return;
    }

    // 导入完成后由 handleIsoImported() 拿到池内卷路径再挂载。
    m_pendingDropIso = path;
    beginCopy(tr("正在准备安装镜像…"));
    m_service->importIso(pool, path);
}

QString VmDetailPage::dropImportPool() const
{
    const auto findPool = [this](const QString &name) {
        for (const libvirtdata::PoolDetail &pool : m_pools) {
            if (pool.name == name)
                return pool.name;
        }
        return QString();
    };

    if (m_appConfig) {
        const QString preferred = findPool(m_appConfig->poolDefault());
        if (!preferred.isEmpty())
            return preferred;
    }
    const QString fallback = findPool(QStringLiteral("default"));
    if (!fallback.isEmpty())
        return fallback;
    for (const libvirtdata::PoolDetail &pool : m_pools) {
        if (pool.active)
            return pool.name;
    }
    return m_pools.isEmpty() ? QString() : m_pools.first().name;
}

void VmDetailPage::handleIsoImported(bool ok, const QString &sourcePath,
                                     const QString &volumePath)
{
    if (m_pendingDropIso.isEmpty() || sourcePath != m_pendingDropIso)
        return;
    m_pendingDropIso.clear();
    if (!ok || volumePath.isEmpty() || !m_service)
        return;    // 失败文案由 operationFinished → showResult 展示
    m_service->changeMedia(m_domainName, volumePath);
}

void VmDetailPage::exportDisks()
{
    if (!m_detailLoaded || !m_service)
        return;
    if (m_detail.state != vmstate::PowerState::Shutoff) {
        QMessageBox::warning(this, tr("备份导出"), tr("请先关机再备份导出。"));
        return;
    }

    const QString dir =
        QFileDialog::getExistingDirectory(this, tr("选择备份导出目录"));
    if (dir.isEmpty())
        return;

    beginCopy(tr("正在备份导出…"));
    m_service->exportDomainDisks(m_domainName, dir);
}

void VmDetailPage::openDisplay()
{
    if (!vmstate::canOpenDisplay(m_detail.state)) {
        QMessageBox::information(this, tr("打开显示"), tr("请先启动虚拟机。"));
        return;
    }

    QString error;
    if (!viewer::launch(m_domainName, false, &error))
        QMessageBox::warning(this, tr("打开显示"), tr("无法打开显示：%1").arg(error));
}

void VmDetailPage::probeSnapshot()
{
    if (!m_detailLoaded)
        return;
    if (m_detail.state != vmstate::PowerState::Shutoff) {
        QMessageBox::warning(this, tr("检测快照能力"), tr("请先关机再检测快照能力。"));
        return;
    }
    if (QMessageBox::question(
            this, tr("检测快照能力"),
            tr("将在关机态创建并立即删除一个临时快照以探测实际能力，是否继续？"),
            QMessageBox::Yes | QMessageBox::No)
        != QMessageBox::Yes) {
        return;
    }
    m_probePending = true;
    updateSnapshotActions();
    m_service->probeSnapshot(m_domainName);
}

void VmDetailPage::resizeSelectedDisk()
{
    const libvirtdata::DiskInfo *selected = selectedDisk();
    if (!selected)
        return;
    const libvirtdata::DiskInfo disk = *selected;

    const capability::ResizeRule gate =
        capability::resizeRule(m_detail.snapshotCount, disk.capacityGiB, disk.capacityGiB + 1);
    if (!gate.allowed) {
        QMessageBox::warning(this, tr("扩容磁盘"), gate.reason);
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("扩容磁盘 %1").arg(disk.target));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    form->addRow(tr("磁盘"), new QLabel(disk.target, &dialog));
    form->addRow(tr("当前容量"),
                 new QLabel(tr("%1 GiB").arg(disk.capacityGiB), &dialog));
    auto *sizeSpin = new QSpinBox(&dialog);
    sizeSpin->setRange(int(disk.capacityGiB) + 1, 4096);
    sizeSpin->setValue(int(disk.capacityGiB) + 1);
    sizeSpin->setSuffix(tr(" GiB"));
    form->addRow(tr("新容量"), sizeSpin);
    layout->addLayout(form);

    const bool running = m_detail.state == vmstate::PowerState::Running;
    auto *note = new QLabel(
        running ? tr("运行中扩容将立即生效；仍需在 guest 内扩展分区/文件系统。")
                : tr("虚拟机未运行：容量将在下次开机时生效。"),
        &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted)
        return;

    const qint64 newGiB = sizeSpin->value();
    if (newGiB <= disk.capacityGiB) {
        QMessageBox::warning(this, tr("扩容磁盘"),
                             tr("新容量必须大于当前容量，不支持缩小。"));
        return;
    }

    m_service->resizeDisk(m_domainName, disk.target, newGiB * 1024LL * 1024 * 1024);
}
