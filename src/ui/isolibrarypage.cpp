#include "isolibrarypage.h"

#include "base/appconfig.h"
#include "base/errorl10n.h"
#include "base/libvirtservice.h"
#include "base/settingslogic.h"
#include "base/wizardlogic.h"
#include "ui/vmlistmodel.h"

#include <QAbstractItemView>
#include <QComboBox>
#include <QDateTime>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressDialog>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace {

constexpr char RECENT_KEY[] = "iso/recent";
constexpr char EXTRA_DIRS_KEY[] = "iso/extraDirs";
constexpr qint64 GiB = 1024LL * 1024 * 1024;

QStringList recentValues()
{
    QSettings settings;
    return settings.value(QLatin1String(RECENT_KEY)).toStringList();
}

} // namespace

IsoLibraryPage::IsoLibraryPage(LibvirtService *service, VmListModel *vmModel, QWidget *parent)
    : QWidget(parent)
    , m_service(service)
    , m_vmModel(vmModel)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 12, 16, 16);
    layout->setSpacing(8);

    // M3a-⑨：页面接收 ISO 拖拽导入。
    setAcceptDrops(true);

    auto *header = new QHBoxLayout;
    auto *title = new QLabel(tr("ISO 库"), this);
    QFont titleFont = title->font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() + 2);
    title->setFont(titleFont);
    m_status = new QLabel(tr("正在准备 ISO 库…"), this);
    m_status->setWordWrap(true);
    auto *refresh = new QPushButton(tr("刷新扫描"), this);
    auto *addDir = new QPushButton(tr("添加目录…"), this);
    header->addWidget(title);
    header->addSpacing(8);
    header->addWidget(m_status, 1);
    header->addWidget(addDir);
    header->addWidget(refresh);
    layout->addLayout(header);

    m_table = new QTableWidget(this);
    m_table->setObjectName(QStringLiteral("isoTable"));
    m_table->setColumnCount(5);
    m_table->setHorizontalHeaderLabels(
        {tr("文件"), tr("大小"), tr("来源"), tr("最近使用"), tr("路径")});
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAcceptDrops(false);
    m_table->viewport()->setAcceptDrops(false);
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    layout->addWidget(m_table, 1);

    auto *actions = new QHBoxLayout;
    m_poolCombo = new QComboBox(this);
    m_importButton = new QPushButton(tr("导入到池"), this);
    m_vmCombo = new QComboBox(this);
    m_mountButton = new QPushButton(tr("挂到光驱"), this);
    m_cleanupButton = new QPushButton(tr("清理未用…"), this);
    actions->addWidget(new QLabel(tr("目标池"), this));
    actions->addWidget(m_poolCombo);
    actions->addWidget(m_importButton);
    actions->addSpacing(12);
    actions->addWidget(new QLabel(tr("虚拟机"), this));
    actions->addWidget(m_vmCombo);
    actions->addWidget(m_mountButton);
    actions->addStretch();
    actions->addWidget(m_cleanupButton);
    layout->addLayout(actions);

    auto *hint = new QLabel(
        tr("清理只删除池内 ISO 卷，不会删除原始文件；「最近使用」自动记录挂载/导入过的镜像。"),
        this);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    connect(refresh, &QPushButton::clicked, this, &IsoLibraryPage::rescan);
    connect(addDir, &QPushButton::clicked, this, &IsoLibraryPage::addScanDir);
    connect(m_importButton, &QPushButton::clicked, this, &IsoLibraryPage::importSelected);
    connect(m_mountButton, &QPushButton::clicked, this, &IsoLibraryPage::mountSelected);
    connect(m_cleanupButton, &QPushButton::clicked, this, &IsoLibraryPage::cleanupUnused);
    connect(m_table, &QTableWidget::itemSelectionChanged,
            this, &IsoLibraryPage::updateActions);

    rebuildEntries();
    updateActions();
}

QStringList IsoLibraryPage::extraScanDirs() const
{
    QSettings settings;
    const QStringList legacy = settings.value(QLatin1String(EXTRA_DIRS_KEY)).toStringList();
    const QStringList configured = m_appConfig ? m_appConfig->isoScanDirs() : QStringList();
    return settingslogic::mergeScanDirs(QStringList(), configured, legacy);
}

void IsoLibraryPage::setAppConfig(AppConfig *config)
{
    m_appConfig = config;
    rebuildEntries();
}

void IsoLibraryPage::setPools(const QVector<libvirtdata::PoolDetail> &pools)
{
    m_pools = pools;
    rebuildEntries();
}

void IsoLibraryPage::rescan()
{
    rebuildEntries();
}

void IsoLibraryPage::addScanDir()
{
    const QString dir = QFileDialog::getExistingDirectory(this, tr("添加 ISO 扫描目录"));
    if (dir.isEmpty())
        return;
    QStringList dirs = extraScanDirs();
    if (!dirs.contains(dir))
        dirs << dir;
    const bool stored = m_appConfig && m_appConfig->setIsoScanDirs(dirs);
    if (!stored) {
        QSettings settings;
        settings.setValue(QLatin1String(EXTRA_DIRS_KEY), dirs);
    }
    rebuildEntries();
}

void IsoLibraryPage::rebuildEntries()
{
    QStringList warnings;
    m_entries = isolibrary::scanDirectories(
        isolibrary::defaultScanDirs() + extraScanDirs(), 200, &warnings);

    for (const libvirtdata::PoolDetail &pool : m_pools) {
        for (const libvirtdata::PoolVolumeInfo &volume : pool.volumes) {
            if (!volume.name.endsWith(QStringLiteral(".iso"), Qt::CaseInsensitive))
                continue;
            isolibrary::IsoEntry entry;
            entry.fileName = volume.name;
            entry.path = volume.path;
            entry.source = QStringLiteral("池内");
            entry.volumeName = volume.name;
            entry.poolName = pool.name;
            entry.sizeBytes = volume.capacityGiB * GiB;
            entry.imported = true;
            m_entries.append(entry);
        }
    }

    applyRecents();
    std::sort(m_entries.begin(), m_entries.end(),
              [](const isolibrary::IsoEntry &a, const isolibrary::IsoEntry &b) {
                  return a.lastUsedAt > b.lastUsedAt;
              });

    m_table->setRowCount(m_entries.size());
    for (int row = 0; row < m_entries.size(); ++row) {
        const isolibrary::IsoEntry &entry = m_entries.at(row);
        const QStringList cells{
            entry.fileName,
            isolibrary::sizeText(entry.sizeBytes),
            entry.source,
            entry.lastUsedAt.isValid()
                ? entry.lastUsedAt.toString(QStringLiteral("yyyy-MM-dd HH:mm"))
                : QStringLiteral("-"),
            entry.path,
        };
        for (int column = 0; column < cells.size(); ++column) {
            auto *item = new QTableWidgetItem(cells.at(column));
            item->setData(Qt::UserRole, row);
            m_table->setItem(row, column, item);
        }
    }

    const QString previousPool = m_poolCombo->currentData().toString();
    m_poolCombo->clear();
    for (const libvirtdata::PoolDetail &pool : m_pools) {
        m_poolCombo->addItem(tr("%1（可用 %2 GiB）").arg(pool.name).arg(pool.availableGiB),
                             pool.name);
    }
    const int poolIndex = m_poolCombo->findData(previousPool);
    if (poolIndex >= 0)
        m_poolCombo->setCurrentIndex(poolIndex);

    const QString previousVm = m_vmCombo->currentText();
    m_vmCombo->clear();
    if (m_vmModel)
        m_vmCombo->addItems(m_vmModel->domainNames());
    const int vmIndex = m_vmCombo->findText(previousVm);
    if (vmIndex >= 0)
        m_vmCombo->setCurrentIndex(vmIndex);

    QString status = tr("共 %1 个 ISO").arg(m_entries.size());
    if (!warnings.isEmpty())
        status += tr("；%1").arg(warnings.join(QStringLiteral("；")));
    m_status->setText(status);
    m_status->setStyleSheet(QString());
    updateActions();
}

void IsoLibraryPage::applyRecents()
{
    QHash<QString, QDateTime> recents;
    for (const QString &value : recentValues()) {
        const QStringList parts = value.split(QLatin1Char('\t'));
        if (parts.size() != 2)
            continue;
        recents.insert(parts.at(0),
                       QDateTime::fromSecsSinceEpoch(parts.at(1).toLongLong()));
    }
    for (isolibrary::IsoEntry &entry : m_entries) {
        const auto it = recents.constFind(entry.path);
        if (it != recents.constEnd()) {
            entry.lastUsedAt = it.value();
            entry.source = QStringLiteral("最近使用 · ") + entry.source;
        }
    }
}

void IsoLibraryPage::recordRecent(const QString &path)
{
    QStringList values = recentValues();
    const QString prefix = path + QLatin1Char('\t');
    for (int i = values.size() - 1; i >= 0; --i) {
        if (values.at(i).startsWith(prefix))
            values.removeAt(i);
    }
    values.prepend(QStringLiteral("%1\t%2")
                       .arg(path)
                       .arg(QDateTime::currentSecsSinceEpoch()));
    while (values.size() > 10)
        values.removeLast();
    QSettings settings;
    settings.setValue(QLatin1String(RECENT_KEY), values);
}

const isolibrary::IsoEntry *IsoLibraryPage::selectedEntry() const
{
    const int row = m_table->currentRow();
    if (row < 0 || row >= m_entries.size())
        return nullptr;
    return &m_entries.at(row);
}

void IsoLibraryPage::updateActions()
{
    const isolibrary::IsoEntry *entry = selectedEntry();
    m_mountButton->setEnabled(entry != nullptr && m_vmCombo->count() > 0);
    m_importButton->setEnabled(entry != nullptr && !entry->imported
                               && m_poolCombo->count() > 0);
    m_cleanupButton->setEnabled(!m_pools.isEmpty());
}

void IsoLibraryPage::importSelected()
{
    const isolibrary::IsoEntry *entry = selectedEntry();
    if (!entry || entry->imported)
        return;
    const QString pool = m_poolCombo->currentData().toString();
    if (pool.isEmpty())
        return;
    if (QMessageBox::question(
            this, tr("导入 ISO"),
            tr("将「%1」导入存储池 %2？会占用池空间，原始文件保留。")
                .arg(entry->fileName, pool),
            QMessageBox::Yes | QMessageBox::No)
        != QMessageBox::Yes) {
        return;
    }

    auto *dialog = new QProgressDialog(tr("正在导入 ISO…"), tr("取消"), 0, 100, this);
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

    recordRecent(entry->path);
    m_service->importIso(pool, entry->path);
}

void IsoLibraryPage::startImport(const QString &path)
{
    const QString pool = m_poolCombo->currentData().toString();
    if (!m_service)
        return;
    if (pool.isEmpty()) {
        showResult(false, tr("请先选择目标存储池。"));
        return;
    }

    auto *dialog = new QProgressDialog(tr("正在导入 ISO…"), tr("取消"), 0, 100, this);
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

    m_service->importIso(pool, path);
}

void IsoLibraryPage::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()
        && wizardlogic::dropIsoError(event->mimeData()->urls()).isEmpty())
        event->acceptProposedAction();
    else
        event->ignore();
}

void IsoLibraryPage::dropEvent(QDropEvent *event)
{
    const QList<QUrl> urls = event->mimeData()->urls();
    const QString problem = wizardlogic::dropIsoError(urls);
    if (!problem.isEmpty()) {
        showResult(false, problem);
        event->ignore();
        return;
    }
    if (m_poolCombo->count() == 0) {
        showResult(false, tr("没有可用的存储池，无法导入 ISO。"));
        event->ignore();
        return;
    }
    event->acceptProposedAction();
    startImport(urls.first().toLocalFile());
}

void IsoLibraryPage::mountSelected()
{
    const isolibrary::IsoEntry *entry = selectedEntry();
    if (!entry)
        return;
    const QString domain = m_vmCombo->currentText();
    if (domain.isEmpty()) {
        QMessageBox::warning(this, tr("挂到光驱"), tr("请选择虚拟机。"));
        return;
    }
    if (!QFileInfo::exists(entry->path)) {
        QMessageBox::warning(this, tr("挂到光驱"),
                             tr("ISO 不存在：%1").arg(entry->path));
        return;
    }
    if (QMessageBox::question(
            this, tr("挂到光驱"),
            tr("把「%1」挂到「%2」的光驱？").arg(entry->fileName, domain),
            QMessageBox::Yes | QMessageBox::No)
        != QMessageBox::Yes) {
        return;
    }
    recordRecent(entry->path);
    m_service->changeMedia(domain, entry->path);
}

void IsoLibraryPage::cleanupUnused()
{
    const int days = QInputDialog::getInt(this, tr("清理未用 ISO"),
                                          tr("清理多少天未使用的池内 ISO？"), 90, 1, 3650, 10);
    const QVector<isolibrary::IsoEntry> candidates =
        isolibrary::cleanupCandidates(m_entries, QDateTime::currentDateTime(), days);
    if (candidates.isEmpty()) {
        QMessageBox::information(this, tr("清理未用 ISO"), tr("没有满足条件的池内 ISO。"));
        return;
    }

    QStringList names;
    for (const isolibrary::IsoEntry &entry : candidates)
        names << tr("%1（池 %2）").arg(entry.fileName, entry.poolName);
    QMessageBox box(this);
    box.setIcon(QMessageBox::Warning);
    box.setWindowTitle(tr("清理未用 ISO"));
    box.setText(tr("将删除 %1 个池内 ISO 卷，原始文件不受影响：").arg(candidates.size()));
    box.setDetailedText(names.join(QLatin1Char('\n')));
    box.setStandardButtons(QMessageBox::Yes | QMessageBox::Cancel);
    if (box.exec() != QMessageBox::Yes)
        return;

    for (const isolibrary::IsoEntry &entry : candidates)
        m_service->deleteIsoVolume(entry.poolName, entry.volumeName);
}

void IsoLibraryPage::showResult(bool ok, const QString &message)
{
    if (m_progress) {
        m_progress->close();
        m_progress->deleteLater();
        m_progress = nullptr;
    }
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
    m_status->setStyleSheet(ok ? QStringLiteral("color: #2e7d32;")
                               : QStringLiteral("color: #d9534f;"));
    if (ok)
        emit refreshRequested();
}

void IsoLibraryPage::showImportProgress(int percent, const QString &message)
{
    if (!m_progress)
        return;
    m_progress->setValue(qBound(0, percent, 100));
    if (!message.isEmpty())
        m_progress->setLabelText(message);
}
