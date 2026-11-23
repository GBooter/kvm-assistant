#include "vmlistpage.h"

#include "vmlistmodel.h"

#include <QAbstractItemView>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QTableView>
#include <QVBoxLayout>

VmListPage::VmListPage(VmListModel *model, QWidget *parent)
    : QWidget(parent)
    , m_model(model)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 12, 16, 16);
    layout->setSpacing(8);

    auto *header = new QHBoxLayout;
    auto *title = new QLabel(tr("虚拟机"), this);
    QFont titleFont = title->font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() + 2);
    title->setFont(titleFont);

    m_status = new QLabel(tr("正在连接 libvirt…"), this);
    auto *refresh = new QPushButton(tr("刷新"), this);

    header->addWidget(title);
    header->addStretch();
    header->addWidget(m_status);
    header->addSpacing(8);
    header->addWidget(refresh);
    layout->addLayout(header);

    m_stack = new QStackedWidget(this);

    m_view = new QTableView(m_stack);
    m_view->setModel(m_model);
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view->setSelectionMode(QAbstractItemView::SingleSelection);
    m_view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_view->setAlternatingRowColors(true);
    m_view->verticalHeader()->setVisible(false);
    m_view->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_view->horizontalHeader()->setSectionResizeMode(VmListModel::Name, QHeaderView::Stretch);
    m_view->horizontalHeader()->setSectionResizeMode(VmListModel::Note, QHeaderView::Stretch);
    m_stack->addWidget(m_view);

    auto *empty = new QLabel(tr("暂无虚拟机。若刚启动 libvirtd，请点击「刷新」。"), m_stack);
    empty->setAlignment(Qt::AlignCenter);
    empty->setWordWrap(true);
    m_stack->addWidget(empty);

    layout->addWidget(m_stack, 1);

    connect(refresh, &QPushButton::clicked, this, &VmListPage::refreshRequested);
    connect(m_model, &QAbstractItemModel::modelReset, this, &VmListPage::updateEmptyState);
    connect(m_model, &QAbstractItemModel::rowsInserted, this, &VmListPage::updateEmptyState);
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, &VmListPage::updateEmptyState);

    updateEmptyState();
}

void VmListPage::setConnectionState(bool connected, const QString &message)
{
    if (connected) {
        m_status->setText(tr("已连接 qemu:///system"));
        m_status->setStyleSheet(QString());
    } else {
        m_status->setText(message.isEmpty() ? tr("libvirt 未连接") : message);
        m_status->setStyleSheet(QStringLiteral("color: #d9534f;"));
    }
}

void VmListPage::updateEmptyState()
{
    m_stack->setCurrentIndex(m_model->rowCount() == 0 ? 1 : 0);
}
