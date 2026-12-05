#include "vmlistpage.h"

#include "base/appconfig.h"
#include "base/domaincopy.h"
#include "base/errorl10n.h"
#include "base/helperclient.h"
#include "base/importlogic.h"
#include "base/libvirtservice.h"
#include "base/vmstate.h"
#include "base/viewerlauncher.h"
#include "vmlistmodel.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAction>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFont>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressDialog>
#include <QPushButton>
#include <QStackedWidget>
#include <QTableView>
#include <QToolButton>
#include <QVBoxLayout>

VmListPage::VmListPage(VmListModel *model, LibvirtService *service, HelperClient *helper,
                       QWidget *parent)
    : QWidget(parent)
    , m_model(model)
    , m_service(service)
    , m_helper(helper)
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
    auto *refresh = new QToolButton(this);
    refresh->setText(tr("刷新"));
    refresh->setToolButtonStyle(Qt::ToolButtonTextOnly);

    header->addWidget(title);
    header->addStretch();
    header->addWidget(m_status);
    header->addSpacing(8);
    header->addWidget(refresh);
    layout->addLayout(header);

    // ---- 操作栏 ----
    auto *actions = new QHBoxLayout;
    actions->setSpacing(6);

    const auto makeButton = [this](QAction *action) {
        auto *button = new QToolButton(this);
        button->setDefaultAction(action);
        button->setToolButtonStyle(Qt::ToolButtonTextOnly);
        return button;
    };

    m_startAction = new QAction(tr("启动"), this);
    m_createAction = new QAction(tr("新建"), this);
    m_importAction = new QAction(tr("导入…"), this);
    m_shutdownAction = new QAction(tr("关机"), this);
    m_deleteAction = new QAction(tr("删除"), this);

    m_forceOffAction = new QAction(tr("强制断电"), this);
    m_pauseAction = new QAction(tr("暂停"), this);
    m_resumeAction = new QAction(tr("恢复"), this);
    m_rebootAction = new QAction(tr("重启"), this);
    m_saveAction = new QAction(tr("保存状态"), this);
    m_restoreAction = new QAction(tr("恢复状态"), this);
    m_discardAction = new QAction(tr("放弃保存"), this);
    m_renameAction = new QAction(tr("重命名"), this);
    m_noteAction = new QAction(tr("备注"), this);
    m_mediaAction = new QAction(tr("更换 ISO"), this);
    m_sendKeyAction = new QAction(tr("发送 Ctrl+Alt+Del"), this);
    m_configureAction = new QAction(tr("配置…"), this);
    m_logAction = new QAction(tr("查看日志"), this);
    m_viewAction = new QAction(tr("打开显示"), this);

    auto *moreMenu = new QMenu(this);
    moreMenu->addAction(m_viewAction);
    moreMenu->addAction(m_configureAction);
    moreMenu->addAction(m_logAction);
    moreMenu->addSeparator();
    moreMenu->addAction(m_forceOffAction);
    moreMenu->addAction(m_pauseAction);
    moreMenu->addAction(m_resumeAction);
    moreMenu->addAction(m_rebootAction);
    moreMenu->addSeparator();
    moreMenu->addAction(m_saveAction);
    moreMenu->addAction(m_restoreAction);
    moreMenu->addAction(m_discardAction);
    moreMenu->addSeparator();
    moreMenu->addAction(m_renameAction);
    moreMenu->addAction(m_noteAction);
    moreMenu->addAction(m_mediaAction);
    moreMenu->addAction(m_sendKeyAction);

    m_moreButton = new QToolButton(this);
    m_moreButton->setText(tr("更多"));
    m_moreButton->setPopupMode(QToolButton::InstantPopup);
    m_moreButton->setMenu(moreMenu);
    m_moreButton->setToolButtonStyle(Qt::ToolButtonTextOnly);

    actions->addWidget(makeButton(m_createAction));
    actions->addWidget(makeButton(m_importAction));
    actions->addWidget(makeButton(m_startAction));
    actions->addWidget(makeButton(m_shutdownAction));
    actions->addWidget(m_moreButton);
    actions->addWidget(makeButton(m_deleteAction));
    actions->addStretch();
    layout->addLayout(actions);

    // ---- 列表 ----
    m_stack = new QStackedWidget(this);
    m_view = new QTableView(m_stack);
    m_view->setModel(m_model);
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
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

    // ---- 连接 ----
    // 列表约每 3 秒刷新一次；模型 reset 会清空选中，导致「更多」菜单/操作按钮失效。
    // 刷新前后按名称恢复选中，保证用户的选择不因后台刷新丢失。
    connect(m_model, &QAbstractItemModel::modelAboutToBeReset, this, [this] {
        m_selectionBeforeReset = selectedNames();
    });
    connect(m_model, &QAbstractItemModel::modelReset, this, [this] {
        if (!m_selectionBeforeReset.isEmpty())
            restoreSelection(m_selectionBeforeReset);
        updateActions();
        openPendingViewers();
    });
    connect(refresh, &QToolButton::clicked, this, &VmListPage::refreshRequested);
    connect(m_createAction, &QAction::triggered, this, &VmListPage::createRequested);
    connect(m_importAction, &QAction::triggered, this, &VmListPage::importBackup);
    connect(m_startAction, &QAction::triggered, this, [this] {
        const QStringList names = selectedNames();
        if (names.isEmpty())
            return;
        m_pendingAutoOpen.clear();
        if (m_appConfig && m_appConfig->autoOpenViewer())
            m_pendingAutoOpen = names;
        m_service->startDomains(names);
    });
    connect(m_shutdownAction, &QAction::triggered, this, [this] {
        const QStringList names = selectedNames();
        if (!names.isEmpty())
            m_service->shutdownDomains(names);
    });

    connect(m_pauseAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (!name.isEmpty())
            m_service->pauseDomain(name);
    });
    connect(m_resumeAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (!name.isEmpty())
            m_service->resumeDomain(name);
    });
    connect(m_forceOffAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (name.isEmpty())
            return;
        const bool needConfirm = !m_appConfig || m_appConfig->confirmForceOff();
        if (needConfirm
            && QMessageBox::warning(this, tr("强制断电"),
                                    tr("强制断电可能导致数据丢失，确定继续？"),
                                    QMessageBox::Yes | QMessageBox::No)
                != QMessageBox::Yes) {
            return;
        }
        m_service->forceOffDomain(name);    });
    connect(m_rebootAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (name.isEmpty())
            return;
        if (QMessageBox::question(this, tr("重启"), tr("确定重启「%1」？").arg(name))
            == QMessageBox::Yes) {
            m_service->rebootDomain(name);
        }
    });
    connect(m_saveAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (!name.isEmpty())
            m_service->saveState(name);
    });
    connect(m_restoreAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (!name.isEmpty())
            m_service->restoreState(name);
    });
    connect(m_discardAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (!name.isEmpty())
            m_service->discardSavedState(name);
    });
    connect(m_renameAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (name.isEmpty())
            return;
        bool ok = false;
        const QString newName = QInputDialog::getText(this, tr("重命名"),
                                                      tr("新名称"), QLineEdit::Normal,
                                                      name, &ok);
        if (ok && !newName.isEmpty() && newName != name)
            m_service->renameDomain(name, newName);
    });
    connect(m_noteAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (name.isEmpty())
            return;
        const auto *info = selectedInfo();
        bool ok = false;
        const QString note = QInputDialog::getText(this, tr("备注"),
                                                   tr("备注（留空清除）"), QLineEdit::Normal,
                                                   info ? info->note : QString(), &ok);
        if (ok)
            m_service->setNote(name, note);
    });
    connect(m_mediaAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (name.isEmpty())
            return;
        const QString iso = QFileDialog::getOpenFileName(
            this, tr("选择 ISO"), QString(),
            tr("ISO 镜像 (*.iso);;所有文件 (*)"));
        if (!iso.isEmpty())
            m_service->changeMedia(name, iso);
    });
    connect(m_sendKeyAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (!name.isEmpty())
            m_service->sendKey(name, QStringLiteral("Ctrl+Alt+Del"));
    });
    connect(m_configureAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (!name.isEmpty())
            emit configureRequested(name);
    });
    connect(m_viewAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (!name.isEmpty())
            openDisplay(name);
    });
    connect(m_logAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (name.isEmpty() || !m_helper)
            return;
        m_pendingLogName = name;
        m_helper->readVmLog(name);
    });
    if (m_helper) {
        connect(m_helper, &HelperClient::finished, this,
                [this](HelperClient::Result result, const QString &output,
                       const QString &error) {
                    if (m_pendingLogName.isEmpty())
                        return;
                    const QString name = m_pendingLogName;
                    m_pendingLogName.clear();

                    QDialog dialog(this);
                    dialog.setWindowTitle(tr("日志 - %1").arg(name));
                    dialog.resize(760, 520);
                    auto *layout = new QVBoxLayout(&dialog);
                    auto *view = new QPlainTextEdit(&dialog);
                    view->setReadOnly(true);
                    if (result == HelperClient::Result::Success)
                        view->setPlainText(output.isEmpty() ? tr("（日志为空）") : output);
                    else if (result == HelperClient::Result::Cancelled)
                        view->setPlainText(tr("已取消授权。"));
                    else
                        view->setPlainText(error.isEmpty()
                                               ? tr("读取日志失败，可能需要管理员授权。")
                                               : error);
                    layout->addWidget(view);
                    auto *buttons =
                        new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
                    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
                    layout->addWidget(buttons);
                    dialog.exec();
                });
    }
    connect(m_view, &QTableView::doubleClicked, this, [this](const QModelIndex &index) {
        const auto *info = m_model->domainAt(index.row());
        if (!info)
            return;
        // D1：运行中/暂停双击打开显示，其余仍进入配置。
        if (vmstate::canOpenDisplay(info->state))
            openDisplay(info->name);
        else
            emit configureRequested(info->name);
    });
    connect(m_deleteAction, &QAction::triggered, this, [this] {
        const QString name = singleSelectedName();
        if (name.isEmpty())
            return;
        QMessageBox box(this);
        box.setIcon(QMessageBox::Warning);
        box.setWindowTitle(tr("删除虚拟机"));
        box.setText(tr("确定删除「%1」？将同时删除其全部快照。").arg(name));
        QAbstractButton *keep = box.addButton(tr("删除，保留磁盘"), QMessageBox::DestructiveRole);
        QAbstractButton *wipe = box.addButton(tr("删除并删除磁盘"), QMessageBox::DestructiveRole);
        box.addButton(QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() == keep)
            m_service->removeDomain(name, false);
        else if (box.clickedButton() == wipe)
            m_service->removeDomain(name, true);
    });

    connect(m_model, &QAbstractItemModel::modelReset, this, &VmListPage::updateActions);
    connect(m_model, &QAbstractItemModel::rowsInserted, this, &VmListPage::updateActions);
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, &VmListPage::updateActions);
    // 模型变化时同步「空列表」占位页，否则首次连接后加载到的虚拟机会被占位页挡住。
    connect(m_model, &QAbstractItemModel::modelReset, this, &VmListPage::updateEmptyState);
    connect(m_model, &QAbstractItemModel::rowsInserted, this, &VmListPage::updateEmptyState);
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, &VmListPage::updateEmptyState);
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &VmListPage::updateActions);

    updateEmptyState();
    updateActions();
}

void VmListPage::setConnectionState(bool connected, const QString &message)
{
    m_connected = connected;
    if (connected) {
        m_status->setText(tr("已连接 qemu:///system"));
        m_status->setStyleSheet(QString());
    } else {
        m_status->setText(message.isEmpty() ? tr("libvirt 未连接") : message);
        m_status->setStyleSheet(QStringLiteral("color: #d9534f;"));
    }
    updateActions();
}

void VmListPage::showOperationResult(bool ok, const QString &message)
{
    if (m_importProgress) {
        m_importProgress->close();
        m_importProgress->deleteLater();
        m_importProgress = nullptr;
    }
    if (ok) {
        m_status->setText(message);
        m_status->setToolTip(QString());
    } else {
        // 启动失败时不要再打开显示，避免 virt-viewer 一直等待。
        m_pendingAutoOpen.clear();
        const errorl10n::Result translated = errorl10n::translate(message);
        m_status->setText(translated.message);
        m_status->setToolTip(translated.mapped && translated.detail != translated.message
                                 ? tr("原文：%1").arg(translated.detail)
                                 : QString());
    }
    m_status->setStyleSheet(ok ? QStringLiteral("color: #2e7d32;")
                               : QStringLiteral("color: #d9534f;"));
}

void VmListPage::setPools(const QVector<libvirtdata::PoolDetail> &pools)
{
    m_pools = pools;
}

void VmListPage::showImportProgress(int percent, const QString &message)
{
    if (!m_importProgress)
        return;
    m_importProgress->setValue(qBound(0, percent, 100));
    if (!message.isEmpty())
        m_importProgress->setLabelText(message);
}

void VmListPage::importBackup()
{
    if (!m_service)
        return;

    const QString dir = QFileDialog::getExistingDirectory(this, tr("选择备份目录"));
    if (dir.isEmpty())
        return;

    const importlogic::BackupInfo backup = importlogic::inspectBackupDir(dir);
    if (!backup.ok) {
        QMessageBox::warning(this, tr("导入恢复"), backup.error);
        return;
    }
    if (m_pools.isEmpty()) {
        QMessageBox::warning(
            this, tr("导入恢复"),
            tr("没有可用的存储池，请先在「存储池」页创建，或点击刷新后重试。"));
        return;
    }

    QStringList existingNames;
    for (int row = 0; row < m_model->rowCount(); ++row) {
        if (const auto *info = m_model->domainAt(row))
            existingNames << info->name;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("导入恢复"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *nameEdit = new QLineEdit(
        importlogic::defaultRestoreName(backup.domainName, existingNames), &dialog);
    auto *poolCombo = new QComboBox(&dialog);
    for (const libvirtdata::PoolDetail &pool : m_pools) {
        poolCombo->addItem(tr("%1（可用 %2 GiB）").arg(pool.name).arg(pool.availableGiB),
                           pool.name);
    }
    form->addRow(tr("来源虚拟机"), new QLabel(backup.domainName, &dialog));
    form->addRow(tr("磁盘数量"), new QLabel(QString::number(backup.disks.size()), &dialog));
    form->addRow(tr("新名称"), nameEdit);
    form->addRow(tr("目标存储池"), poolCombo);
    layout->addLayout(form);

    auto *note = new QLabel(
        tr("备份磁盘会复制到所选存储池，并生成新的 UUID、MAC 与磁盘路径；"
           "恢复后需手动开机。"),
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

    const QString name = nameEdit->text().trimmed();
    const QString problem = domaincopy::nameError(name, existingNames);
    if (!problem.isEmpty()) {
        QMessageBox::warning(this, tr("导入恢复"), problem);
        return;
    }
    if (poolCombo->currentIndex() < 0) {
        QMessageBox::warning(this, tr("导入恢复"), tr("请选择目标存储池。"));
        return;
    }

    if (m_importProgress) {
        m_importProgress->close();
        m_importProgress->deleteLater();
    }
    auto *progress = new QProgressDialog(tr("正在导入恢复…"), tr("取消"), 0, 100, this);
    progress->setWindowTitle(tr("导入恢复"));
    progress->setWindowModality(Qt::WindowModal);
    progress->setMinimumDuration(0);
    progress->setAutoClose(false);
    progress->setAutoReset(false);
    connect(progress, &QProgressDialog::canceled, this, [this] {
        if (m_service)
            m_service->cancelCopy();
    });
    m_importProgress = progress;
    progress->show();

    m_service->importDomainBackup(dir, name, poolCombo->currentData().toString());
}

QStringList VmListPage::selectedNames() const
{
    QStringList names;
    const QModelIndexList rows = m_view->selectionModel()->selectedRows(0);
    for (const QModelIndex &index : rows) {
        const auto *info = m_model->domainAt(index.row());
        if (info)
            names << info->name;
    }
    return names;
}

void VmListPage::restoreSelection(const QStringList &names)
{
    QItemSelectionModel *selection = m_view->selectionModel();
    if (!selection)
        return;
    for (int row = 0; row < m_model->rowCount(); ++row) {
        const auto *info = m_model->domainAt(row);
        if (info && names.contains(info->name))
            selection->select(m_model->index(row, 0),
                              QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
}

QString VmListPage::singleSelectedName()
{
    const QStringList names = selectedNames();
    if (names.size() == 1)
        return names.first();
    m_status->setText(tr("请先选择一台虚拟机"));
    m_status->setStyleSheet(QStringLiteral("color: #d9534f;"));
    return QString();
}

const libvirtdata::DomainInfo *VmListPage::selectedInfo() const
{
    const QModelIndexList rows = m_view->selectionModel()->selectedRows(0);
    if (rows.size() != 1)
        return nullptr;
    return m_model->domainAt(rows.first().row());
}

void VmListPage::updateActions()
{
    const bool enabled = m_connected && m_service;
    const QStringList names = selectedNames();
    const auto *info = selectedInfo();
    const vmstate::PowerState state = info ? info->state : vmstate::PowerState::Unknown;

    bool anyStart = false;
    bool anyShutdown = false;
    for (const QString &name : names) {
        for (int row = 0; row < m_model->rowCount(); ++row) {
            const auto *rowInfo = m_model->domainAt(row);
            if (rowInfo && rowInfo->name == name) {
                anyStart = anyStart || vmstate::canStart(rowInfo->state);
                anyShutdown = anyShutdown || vmstate::canShutdown(rowInfo->state);
                break;
            }
        }
    }

    const bool one = info != nullptr;
    m_createAction->setEnabled(enabled);
    m_importAction->setEnabled(enabled);
    m_startAction->setEnabled(enabled && anyStart);
    m_shutdownAction->setEnabled(enabled && anyShutdown);
    m_deleteAction->setEnabled(enabled && one && state == vmstate::PowerState::Shutoff);
    m_forceOffAction->setEnabled(enabled && one && state != vmstate::PowerState::Shutoff
                                 && state != vmstate::PowerState::Unknown);
    m_pauseAction->setEnabled(enabled && one && state == vmstate::PowerState::Running);
    m_resumeAction->setEnabled(enabled && one && state == vmstate::PowerState::Paused);
    m_rebootAction->setEnabled(enabled && one && state == vmstate::PowerState::Running);
    m_saveAction->setEnabled(enabled && one && vmstate::canSave(state));
    m_restoreAction->setEnabled(enabled && one && state == vmstate::PowerState::Shutoff);
    m_discardAction->setEnabled(enabled && one && state == vmstate::PowerState::Shutoff);
    const auto *selected = selectedInfo();
    const bool uefiRenameBlocked = selected && selected->uefi;
    m_renameAction->setEnabled(enabled && one && state == vmstate::PowerState::Shutoff
                               && !uefiRenameBlocked);
    m_renameAction->setToolTip(uefiRenameBlocked
                                   ? tr("UEFI 虚拟机重命名后 NVRAM 不会同步，已禁用")
                                   : QString());
    m_noteAction->setEnabled(enabled && one);
    m_mediaAction->setEnabled(enabled && one);
    m_sendKeyAction->setEnabled(enabled && one && state == vmstate::PowerState::Running);
    m_configureAction->setEnabled(enabled && one);
    m_viewAction->setEnabled(enabled && one);
    m_logAction->setEnabled(enabled && one);
    m_moreButton->setEnabled(enabled && one);
}

void VmListPage::openDisplay(const QString &name)
{
    const libvirtdata::DomainInfo *info = nullptr;
    for (int row = 0; row < m_model->rowCount(); ++row) {
        const auto *candidate = m_model->domainAt(row);
        if (candidate && candidate->name == name) {
            info = candidate;
            break;
        }
    }
    if (!info)
        return;
    if (!vmstate::canOpenDisplay(info->state)) {
        QMessageBox::information(this, tr("打开显示"), tr("请先启动「%1」。").arg(name));
        return;
    }

    QString error;
    if (!viewer::launch(name, false, &error))
        showOperationResult(false, tr("打开显示失败：%1").arg(error));
}

void VmListPage::openPendingViewers()
{
    if (m_pendingAutoOpen.isEmpty())
        return;
    QStringList remaining;
    for (const QString &name : m_pendingAutoOpen) {
        const libvirtdata::DomainInfo *info = nullptr;
        for (int row = 0; row < m_model->rowCount(); ++row) {
            const auto *candidate = m_model->domainAt(row);
            if (candidate && candidate->name == name) {
                info = candidate;
                break;
            }
        }
        if (!info)
            continue;
        if (vmstate::canOpenDisplay(info->state)) {
            QString error;
            if (!viewer::launch(name, false, &error))
                showOperationResult(false, tr("启动后打开显示失败：%1").arg(error));
        } else {
            remaining << name;
        }
    }
    m_pendingAutoOpen = remaining;
}

void VmListPage::updateEmptyState()
{
    m_stack->setCurrentIndex(m_model->rowCount() == 0 ? 1 : 0);
}
