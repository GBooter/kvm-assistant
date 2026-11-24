#include "vmdetailpage.h"

#include "base/libvirtservice.h"
#include "base/domaincopy.h"
#include "base/vmstate.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFont>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QTabBar>
#include <QTableWidget>
#include <QTableWidgetItem>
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
    pages->addWidget(buildDiskTab());
    pages->addWidget(buildSnapshotTab());
    pages->addWidget(buildNetworkTab());
    pages->addWidget(buildBootTab());
    pages->addWidget(buildDisplayTab());
    connect(tabs, &QTabBar::currentChanged, pages, &QStackedWidget::setCurrentIndex);

    layout->addWidget(tabs);
    layout->addWidget(pages, 1);

    // ---- 统一事务栏（本批只读预览） ----
    auto *bar = new QHBoxLayout;
    m_previewLabel = new QLabel(this);
    m_previewLabel->setWordWrap(true);
    m_applyButton = new QPushButton(tr("应用"), this);
    m_revertButton = new QPushButton(tr("恢复"), this);
    m_applyButton->setEnabled(false);
    m_revertButton->setEnabled(false);
    m_previewLabel->setText(tr("无未应用修改（本版本为只读预览，修改功能随后续批次开放）"));
    bar->addWidget(m_previewLabel, 1);
    bar->addWidget(m_revertButton);
    bar->addWidget(m_applyButton);
    layout->addLayout(bar);

    m_transaction.setApplied(QStringLiteral("vcpu"), tr("CPU 核心数"), QStringLiteral("-"));
    m_transaction.setApplied(QStringLiteral("memory"), tr("内存"), QStringLiteral("-"));
}

QString VmDetailPage::domainName() const
{
    return m_domainName;
}

QWidget *VmDetailPage::buildComputeTab()
{
    auto *page = new QWidget(this);
    auto *form = new QFormLayout(page);
    m_vcpuValue = new QLabel(QStringLiteral("-"), page);
    m_memoryValue = new QLabel(QStringLiteral("-"), page);
    m_firmwareValue = new QLabel(QStringLiteral("-"), page);
    m_noteValue = new QLabel(QStringLiteral("-"), page);
    m_noteValue->setWordWrap(true);
    form->addRow(tr("CPU 核心数"), m_vcpuValue);
    form->addRow(tr("内存"), m_memoryValue);
    form->addRow(tr("固件"), m_firmwareValue);
    form->addRow(tr("备注"), m_noteValue);
    return page;
}

QWidget *VmDetailPage::buildDiskTab()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);

    m_diskTable = new QTableWidget(page);
    m_diskTable->setObjectName(QStringLiteral("diskTable"));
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
    buttons->addWidget(refresh);
    buttons->addWidget(m_resizeDiskButton);
    buttons->addWidget(m_migrateButton);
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
    buttons->addWidget(m_createSnapshot);
    buttons->addWidget(m_revertSnapshot);
    buttons->addWidget(m_deleteSnapshot);
    buttons->addStretch();
    layout->addLayout(buttons);

    m_snapshotHint = new QLabel(
        tr("提示：快照不是备份；快照链越深性能越差。cdrom/ISO 不参与快照。"), page);
    m_snapshotHint->setWordWrap(true);
    layout->addWidget(m_snapshotHint);

    connect(m_createSnapshot, &QPushButton::clicked, this, &VmDetailPage::createSnapshot);
    connect(m_revertSnapshot, &QPushButton::clicked, this, &VmDetailPage::revertSelectedSnapshot);
    connect(m_deleteSnapshot, &QPushButton::clicked, this, &VmDetailPage::deleteSelectedSnapshot);
    connect(m_snapshotView->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &VmDetailPage::updateSnapshotActions);

    return page;
}

QWidget *VmDetailPage::buildNetworkTab()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    auto *label = new QLabel(
        tr("网络配置将在场景化网络批次提供：NAT 一键上网与 IP 直显归 M3b；"
           "本页暂不提供网卡修改。"),
        page);
    label->setWordWrap(true);
    layout->addWidget(label);
    layout->addStretch();
    return page;
}

QWidget *VmDetailPage::buildBootTab()
{
    auto *page = new QWidget(this);
    auto *form = new QFormLayout(page);
    m_bootValue = new QLabel(QStringLiteral("-"), page);
    m_autostartValue = new QLabel(QStringLiteral("-"), page);
    form->addRow(tr("引导顺序"), m_bootValue);
    form->addRow(tr("开机自启"), m_autostartValue);
    auto *note = new QLabel(tr("修改引导顺序与自启将在后续批次开放。"), page);
    note->setWordWrap(true);
    form->addRow(QString(), note);
    return page;
}

QWidget *VmDetailPage::buildDisplayTab()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    auto *label = new QLabel(
        tr("显示配置将在后续批次提供。剪贴板、自动分辨率与声音需要 guest 内安装 "
           "vdagent（Linux）或 virtio-win 工具（Windows）。"),
        page);
    label->setWordWrap(true);
    layout->addWidget(label);
    layout->addStretch();
    return page;
}

void VmDetailPage::setDetail(const QString &name, const libvirtdata::DomainDetail &detail)
{
    if (name != m_domainName)
        return;

    m_detail = detail;
    m_detailLoaded = true;
    m_stateLabel->setText(vmstate::text(detail.state));
    m_vcpuValue->setText(vmstate::vcpuText(detail.vcpu));
    m_memoryValue->setText(vmstate::memoryText(detail.memoryMiB));
    m_firmwareValue->setText(firmwareText(detail.uefi));
    m_noteValue->setText(detail.note.isEmpty() ? tr("（无）") : detail.note);
    m_bootValue->setText(detail.bootOrder.isEmpty()
                             ? tr("默认")
                             : detail.bootOrder.join(QStringLiteral(" → ")));
    m_autostartValue->setText(detail.autostart ? tr("已开启") : tr("已关闭"));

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

    m_transaction.setApplied(QStringLiteral("vcpu"), tr("CPU 核心数"),
                             QString::number(detail.vcpu));
    m_transaction.setApplied(QStringLiteral("memory"), tr("内存"),
                             QStringLiteral("%1 MiB").arg(detail.memoryMiB));
    m_previewLabel->setText(m_transaction.isDirty()
                                ? m_transaction.previewText()
                                : tr("无未应用修改（本版本为只读预览，修改功能随后续批次开放）"));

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
    m_status->setText(message);
    m_status->setStyleSheet(ok ? QStringLiteral("color: #2e7d32;")
                               : QStringLiteral("color: #d9534f;"));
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

    if (m_capability.allowed) {
        m_gateBanner->setText(
            tr("快照可用（判定来源：静态能力表，未做实例探测）。"));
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

    const libvirtdata::DiskInfo *disk = selectedDisk();
    const bool usable = m_detailLoaded && disk
                        && disk->device == QLatin1String("disk")
                        && !disk->path.isEmpty();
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
    layout->addLayout(form);
    auto *note = new QLabel(
        tr("克隆会完整复制磁盘（保留内部快照），新域使用新 UUID、MAC 与磁盘路径；"
           "克隆后需手动开机。"),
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

    const QString newName = nameEdit->text().trimmed();
    const QString problem = domaincopy::nameError(newName, QStringList{m_domainName});
    if (!problem.isEmpty()) {
        QMessageBox::warning(this, tr("克隆"), problem);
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
