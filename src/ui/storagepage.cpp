#include "storagepage.h"

#include "base/errorl10n.h"
#include "base/uitokens.h"
#include "base/libvirtservice.h"
#include "base/poolpolicy.h"

#include <QAbstractItemView>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFont>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSplitter>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

StoragePage::StoragePage(LibvirtService *service, QWidget *parent)
    : QWidget(parent)
    , m_service(service)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 12, 16, 16);
    layout->setSpacing(8);

    auto *header = new QHBoxLayout;
    auto *title = new QLabel(tr("存储池"), this);
    QFont titleFont = title->font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() + 2);
    title->setFont(titleFont);
    m_status = new QLabel(tr("正在读取存储池…"), this);
    m_status->setWordWrap(true);
    auto *refresh = new QPushButton(tr("刷新"), this);
    auto *create = new QPushButton(tr("新建目录池"), this);
    m_deleteButton = new QPushButton(tr("删除池"), this);
    header->addWidget(title);
    header->addSpacing(8);
    header->addWidget(m_status, 1);
    header->addWidget(refresh);
    header->addWidget(create);
    header->addWidget(m_deleteButton);
    layout->addLayout(header);

    // 主从布局：左侧池列表（紧凑），右侧选中池的卷详情表格。池数量多时
    // 左侧是纵向可扫描列表，不再像横排卡片那样挤成卡片墙。
    auto *splitter = new QSplitter(Qt::Horizontal, this);

    m_table = new QTableWidget(splitter);
    m_table->setColumnCount(3);
    m_table->setHorizontalHeaderLabels({tr("名称"), tr("可用/容量"), tr("卷数")});
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    splitter->addWidget(m_table);

    auto *detailPane = new QWidget(splitter);
    auto *detailLayout = new QVBoxLayout(detailPane);
    detailLayout->setContentsMargins(8, 0, 0, 0);

    auto *detailTitle = new QLabel(tr("卷与引用"), detailPane);
    QFont detailFont = detailTitle->font();
    detailFont.setBold(true);
    detailTitle->setFont(detailFont);
    detailLayout->addWidget(detailTitle);

    m_usageSummary = new QLabel(detailPane);
    m_usageSummary->setWordWrap(true);
    detailLayout->addWidget(m_usageSummary);

    m_volumesTable = new QTableWidget(detailPane);
    m_volumesTable->setColumnCount(5);
    m_volumesTable->setHorizontalHeaderLabels(
        {tr("名称"), tr("格式"), tr("容量 GiB"), tr("引用"), tr("路径")});
    m_volumesTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_volumesTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_volumesTable->verticalHeader()->setVisible(false);
    m_volumesTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_volumesTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    detailLayout->addWidget(m_volumesTable, 1);

    splitter->addWidget(detailPane);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 2);
    layout->addWidget(splitter, 1);

    auto *hint = new QLabel(
        tr("删除池仅移除定义，不删除目录中的文件；被虚拟机引用的池会阻止删除。"),
        this);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    connect(refresh, &QPushButton::clicked, this, &StoragePage::refreshRequested);
    connect(create, &QPushButton::clicked, this, &StoragePage::createPool);
    connect(m_deleteButton, &QPushButton::clicked, this, &StoragePage::deleteSelectedPool);
    connect(m_table, &QTableWidget::itemSelectionChanged,
            this, &StoragePage::updateSelection);

    updateActions();
}

void StoragePage::setPools(const QVector<libvirtdata::PoolDetail> &pools)
{
    m_pools = pools;
    m_table->setRowCount(pools.size());

    for (int row = 0; row < pools.size(); ++row) {
        const libvirtdata::PoolDetail &pool = pools.at(row);
        int referenced = 0;
        for (const libvirtdata::PoolVolumeInfo &volume : pool.volumes) {
            if (!volume.usedBy.isEmpty())
                ++referenced;
        }

        const QStringList cells{
            pool.name,
            QStringLiteral("%1 / %2 GiB").arg(pool.availableGiB).arg(pool.capacityGiB),
            QString::number(pool.volumes.size()),
        };
        for (int column = 0; column < cells.size(); ++column) {
            auto *item = new QTableWidgetItem(cells.at(column));
            item->setData(Qt::UserRole, pool.name);
            if (column == 0) {
                // 名称列悬停显示完整路径与引用数（左侧紧凑列表放不下）。
                item->setToolTip(tr("%1\n%2\n%3")
                                 .arg(pool.name, pool.path,
                                      referenced > 0 ? tr("%1 个卷被引用").arg(referenced)
                                                     : tr("无引用")));
            }
            m_table->setItem(row, column, item);
        }
    }

    if (!pools.isEmpty() && m_table->currentRow() < 0)
        m_table->selectRow(0);
    updateSelection();
}

void StoragePage::showResult(bool ok, const QString &message)
{
    if (ok) {
        m_status->setText(message);
        m_status->setToolTip(QString());
    } else {
        const errorl10n::Result translated = errorl10n::translate(message);
        m_status->setText(translated.message);
        m_status->setToolTip(translated.mapped && translated.detail != translated.message
                                 ? tr("原文：%1").arg(translated.detail)
                                 : QString());
    }
    m_status->setStyleSheet(ok ? uitokens::successTextStyle()
                               : uitokens::errorTextStyle());
    if (ok)
        emit refreshRequested();
}

void StoragePage::showReadError(const QString &target, const QString &message)
{
    m_status->setText(tr("%1读取失败：%2").arg(target, message));
    m_status->setStyleSheet(uitokens::errorTextStyle());
}

int StoragePage::selectedRow() const
{
    return m_table->currentRow();
}

const libvirtdata::PoolDetail *StoragePage::selectedPool() const
{
    const int row = selectedRow();
    if (row < 0 || row >= m_pools.size())
        return nullptr;
    return &m_pools.at(row);
}

void StoragePage::updateSelection()
{
    const libvirtdata::PoolDetail *pool = selectedPool();
    if (!pool) {
        m_usageSummary->clear();
        m_volumesTable->setRowCount(0);
        updateActions();
        return;
    }

    m_usageSummary->setText(poolpolicy::usageSummary(*pool));
    m_volumesTable->setRowCount(pool->volumes.size());
    for (int row = 0; row < pool->volumes.size(); ++row) {
        const libvirtdata::PoolVolumeInfo &volume = pool->volumes.at(row);
        const QString used = volume.usedBy.isEmpty()
            ? tr("未引用")
            : volume.usedBy.join(QStringLiteral("、"));
        const QStringList cells{
            volume.name,
            volume.format.isEmpty() ? tr("未知") : volume.format,
            QString::number(volume.capacityGiB),
            used,
            volume.path,
        };
        for (int column = 0; column < cells.size(); ++column) {
            auto *item = new QTableWidgetItem(cells.at(column));
            if (column == 4)
                item->setToolTip(volume.path);
            if (!volume.usedBy.isEmpty() && column == 3)
                item->setToolTip(tr("被引用：%1").arg(used));
            m_volumesTable->setItem(row, column, item);
        }
    }
    updateActions();
}

void StoragePage::updateActions()
{
    const libvirtdata::PoolDetail *pool = selectedPool();
    m_deleteButton->setEnabled(pool != nullptr);
}

void StoragePage::createPool()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("新建目录池"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *nameEdit = new QLineEdit(&dialog);
    auto *pathEdit = new QLineEdit(&dialog);
    auto *browse = new QPushButton(tr("浏览…"), &dialog);
    auto *pathRow = new QHBoxLayout;
    pathRow->addWidget(pathEdit, 1);
    pathRow->addWidget(browse);
    form->addRow(tr("名称"), nameEdit);
    form->addRow(tr("存储目录"), pathRow);
    layout->addLayout(form);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         &dialog);
    layout->addWidget(buttons);
    connect(browse, &QPushButton::clicked, &dialog, [this, pathEdit] {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("选择存储目录"));
        if (!dir.isEmpty())
            pathEdit->setText(dir);
    });
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted)
        return;

    QStringList names;
    QStringList paths;
    for (const libvirtdata::PoolDetail &pool : m_pools) {
        names << pool.name;
        paths << pool.path;
    }

    const QString nameProblem = poolpolicy::nameError(nameEdit->text(), names);
    if (!nameProblem.isEmpty()) {
        QMessageBox::warning(this, tr("新建目录池"), nameProblem);
        return;
    }
    const QString pathProblem = poolpolicy::pathError(pathEdit->text(), paths);
    if (!pathProblem.isEmpty()) {
        QMessageBox::warning(this, tr("新建目录池"), pathProblem);
        return;
    }

    m_service->createPool(nameEdit->text().trimmed(), pathEdit->text());
}

void StoragePage::deleteSelectedPool()
{
    const libvirtdata::PoolDetail *pool = selectedPool();
    if (!pool)
        return;

    const QString blocker = poolpolicy::deleteBlocker(*pool);
    if (!blocker.isEmpty()) {
        QMessageBox::warning(this, tr("删除存储池"), blocker);
        return;
    }

    if (QMessageBox::question(
            this, tr("删除存储池"),
            tr("确定删除存储池「%1」？\n仅移除池定义，不删除目录中的文件。").arg(pool->name),
            QMessageBox::Yes | QMessageBox::No)
        == QMessageBox::Yes) {
        m_service->deletePool(pool->name, false);
    }
}
