#include "isolibrarypage.h"

#include "base/appconfig.h"
#include "base/uitokens.h"
#include "base/downloadlogic.h"
#include "base/errorl10n.h"
#include "base/isodownloader.h"
#include "base/libvirtservice.h"
#include "base/settingslogic.h"
#include "base/wizardlogic.h"
#include "ui/vmlistmodel.h"

#include <DDialog>

#include <QAbstractItemView>
#include <QComboBox>
#include <QDateTime>
#include <QDebug>
#include <QDialog>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressDialog>
#include <QPushButton>
#include <QSet>
#include <QSettings>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

DWIDGET_USE_NAMESPACE

namespace {

constexpr char RECENT_KEY[] = "iso/recent";
constexpr char EXTRA_DIRS_KEY[] = "iso/extraDirs";
constexpr char FAVORITE_KEY[] = "iso/favorites";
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
    m_downloadButton = new QPushButton(tr("从 URL 下载…"), this);
    auto *refresh = new QPushButton(tr("刷新扫描"), this);
    auto *addDir = new QPushButton(tr("添加目录…"), this);
    header->addWidget(title);
    header->addSpacing(8);
    header->addWidget(m_status, 1);
    header->addWidget(m_downloadButton);
    header->addWidget(addDir);
    header->addWidget(refresh);
    layout->addLayout(header);

    // 1.3.4：主从布局——左侧「来源/池」列表，右侧搜索 + 排序 + 卷表格。
    // 原「来源」下拉升级为列表，功能不丢：全部 / 收藏 / 最近使用 / 池内·<池> / 扫描目录。
    auto *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setObjectName(QStringLiteral("isoSplitter"));

    m_sourceList = new QListWidget(splitter);
    m_sourceList->setObjectName(QStringLiteral("isoSourceList"));
    m_sourceList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_sourceList->setFrameShape(QFrame::NoFrame);
    m_sourceList->setMinimumWidth(140);
    m_sourceList->setMaximumWidth(240);
    splitter->addWidget(m_sourceList);

    auto *rightPane = new QWidget(splitter);
    auto *rightLayout = new QVBoxLayout(rightPane);
    rightLayout->setContentsMargins(8, 0, 0, 0);
    rightLayout->setSpacing(8);

    auto *tools = new QHBoxLayout;
    m_search = new QLineEdit(rightPane);
    m_search->setObjectName(QStringLiteral("isoSearch"));
    m_search->setPlaceholderText(tr("搜索文件名、来源或路径…"));
    m_search->setClearButtonEnabled(true);
    m_sortCombo = new QComboBox(rightPane);
    m_sortCombo->setObjectName(QStringLiteral("isoSort"));
    m_sortCombo->setMinimumWidth(108);   // 避免「最近使用」被截断成「最近…」
    m_sortCombo->addItem(tr("最近使用"), QStringLiteral("recent"));
    m_sortCombo->addItem(tr("按名称"), QStringLiteral("name"));
    m_sortCombo->addItem(tr("按大小"), QStringLiteral("size"));
    m_favoriteButton = new QPushButton(tr("收藏"), rightPane);
    m_favoriteButton->setObjectName(QStringLiteral("isoFavorite"));
    m_favoriteButton->setCheckable(true);
    m_favoriteButton->setToolTip(tr("收藏/取消收藏选中的 ISO；收藏项在左侧「收藏」中可见。"));
    tools->addWidget(m_search, 1);
    tools->addWidget(m_sortCombo);
    tools->addWidget(m_favoriteButton);
    rightLayout->addLayout(tools);

    m_table = new QTableWidget(rightPane);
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
    rightLayout->addWidget(m_table, 1);

    splitter->addWidget(rightPane);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({190, 760});
    layout->addWidget(splitter, 1);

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
    connect(m_downloadButton, &QPushButton::clicked, this, &IsoLibraryPage::downloadFromUrl);
    connect(m_importButton, &QPushButton::clicked, this, &IsoLibraryPage::importSelected);
    connect(m_mountButton, &QPushButton::clicked, this, &IsoLibraryPage::mountSelected);
    connect(m_cleanupButton, &QPushButton::clicked, this, &IsoLibraryPage::cleanupUnused);
    connect(m_table, &QTableWidget::itemSelectionChanged,
            this, &IsoLibraryPage::updateActions);
    connect(m_search, &QLineEdit::textChanged, this, &IsoLibraryPage::applyEntryView);
    connect(m_sourceList, &QListWidget::currentRowChanged,
            this, &IsoLibraryPage::applyEntryView);
    connect(m_sortCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &IsoLibraryPage::applyEntryView);
    connect(m_favoriteButton, &QPushButton::clicked, this, &IsoLibraryPage::toggleFavorite);

    m_downloader = new IsoDownloader(this);
    connect(m_downloader, &IsoDownloader::progress, this, &IsoLibraryPage::onDownloadProgress);
    connect(m_downloader, &IsoDownloader::finished, this, &IsoLibraryPage::onDownloadFinished);
    if (m_service) {
        connect(m_service, &LibvirtService::isoImported,
                this, &IsoLibraryPage::handleIsoImported);
    }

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

void IsoLibraryPage::downloadFromUrl()
{
    DDialog dialog(this);
    dialog.setTitle(tr("从 URL 下载 ISO"));
    dialog.setIcon(QIcon::fromTheme(QStringLiteral("download")));
    dialog.setMinimumWidth(560);
    dialog.setOnButtonClickedClose(false);

    auto *content = new QWidget(&dialog);
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(8);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto *urlEdit = new QLineEdit(content);
    urlEdit->setPlaceholderText(QStringLiteral("https://example.com/ubuntu.iso"));
    auto *shaEdit = new QLineEdit(content);
    shaEdit->setPlaceholderText(tr("可选，64 位十六进制"));
    auto *nameEdit = new QLineEdit(content);
    nameEdit->setReadOnly(true);
    nameEdit->setText(downloadlogic::suggestedFileName(QString()));
    form->addRow(tr("下载地址"), urlEdit);
    form->addRow(tr("SHA-256"), shaEdit);
    form->addRow(tr("文件名"), nameEdit);

    auto *hint = new QLabel(content);
    hint->setWordWrap(true);
    hint->setStyleSheet(uitokens::errorTextStyle());
    hint->hide();

    contentLayout->addLayout(form);
    contentLayout->addWidget(hint);
    dialog.addContent(content);

    connect(urlEdit, &QLineEdit::textChanged, &dialog, [nameEdit](const QString &text) {
        nameEdit->setText(downloadlogic::suggestedFileName(text.trimmed()));
    });

    dialog.addButton(tr("取消"));
    dialog.addButton(tr("下载"), true, DDialog::ButtonRecommend);

    QString url;
    QString sha256;
    bool accepted = false;
    connect(&dialog, &DDialog::buttonClicked, &dialog,
            [&](int index, const QString &) {
                if (index != 1) {
                    dialog.reject();
                    return;
                }
                const QString candidate = urlEdit->text().trimmed();
                if (!downloadlogic::isSupportedUrl(candidate)) {
                    hint->setText(
                        tr("请输入以 http:// 或 https:// 开头的地址（不能包含空格）。"));
                    hint->show();
                    return;
                }
                if (!m_downloader->aria2Available()) {
                    QMessageBox::warning(&dialog, tr("缺少下载组件"),
                                         tr("未检测到 aria2c，请先安装 aria2 软件包"));
                    return;
                }
                url = candidate;
                sha256 = shaEdit->text().trimmed();
                accepted = true;
                dialog.accept();
            });

    if (dialog.exec() != QDialog::Accepted || !accepted)
        return;

    const QString fileName = downloadlogic::suggestedFileName(url);
    m_downloadCancelled = false;

    auto *progressDialog =
        new QProgressDialog(tr("正在准备下载 %1…").arg(fileName), tr("取消"), 0, 100, this);
    progressDialog->setWindowTitle(tr("从 URL 下载 ISO"));
    progressDialog->setWindowModality(Qt::WindowModal);
    progressDialog->setMinimumDuration(0);
    progressDialog->setAutoClose(false);
    progressDialog->setAutoReset(false);
    progressDialog->setValue(0);
    connect(progressDialog, &QProgressDialog::canceled, this, &IsoLibraryPage::cancelDownload);
    m_downloadDialog = progressDialog;
    progressDialog->show();

    setDownloadActive(true);
    m_downloader->start(url, sha256, fileName);
}

void IsoLibraryPage::cancelDownload()
{
    if (!m_downloadActive)
        return;
    m_downloadCancelled = true;
    setDownloadActive(false);
    m_downloader->cancel();
    m_status->setText(tr("已取消下载。"));
    m_status->setStyleSheet(QString());
    m_status->setToolTip(QString());
}

void IsoLibraryPage::onDownloadProgress(const downloadlogic::DownloadProgress &progress)
{
    if (!m_downloadDialog)
        return;
    m_downloadDialog->setValue(qBound(0, progress.percent, 100));
    m_downloadDialog->setLabelText(
        tr("正在下载：%1% · %2").arg(progress.percent).arg(progress.speed));
}

void IsoLibraryPage::onDownloadFinished(bool ok, const QString &filePath,
                                        const QString &error)
{
    if (m_downloadDialog) {
        QProgressDialog *dialog = m_downloadDialog;
        m_downloadDialog = nullptr;
        // 关闭进度框可能触发 canceled()，先断开避免误走取消清理。
        disconnect(dialog, nullptr, this, nullptr);
        dialog->close();
        dialog->deleteLater();
    }
    if (!m_downloadActive)
        return;
    setDownloadActive(false);

    if (!ok) {
        if (m_downloadCancelled) {
            m_downloadCancelled = false;
            m_status->setText(tr("已取消下载。"));
            m_status->setStyleSheet(QString());
            m_status->setToolTip(QString());
            return;
        }
        qWarning("ISO 下载失败：%s（文件：%s）", qUtf8Printable(error),
                 qUtf8Printable(filePath));
        showResult(false, error);
        if (!filePath.isEmpty())
            m_status->setToolTip(tr("已保留临时文件：%1").arg(filePath));
        return;
    }

    const QString pool = defaultPoolName();
    if (pool.isEmpty()) {
        showResult(false, tr("没有可用的存储池，已下载文件保存在：%1").arg(filePath));
        return;
    }
    m_pendingImportPath = filePath;
    startImportToPool(pool, filePath);
}

void IsoLibraryPage::handleIsoImported(bool ok, const QString &sourcePath,
                                       const QString &volumePath)
{
    if (m_pendingImportPath.isEmpty()) {
        // 直接从扫描目录导入（非 URL 下载）也以 isoImported 为完成信号：
        // 先关闭进度框，避免排队中的进度信号打到已销毁的窗口。
        closeProgress();
        if (ok)
            rebuildEntries();
        return;
    }
    if (sourcePath != m_pendingImportPath)
        return;

    const QString source = m_pendingImportPath;
    m_pendingImportPath.clear();
    closeProgress();

    if (!ok || volumePath.isEmpty()) {
        showResult(false, tr("导入失败，下载文件保留在：%1").arg(source));
        return;
    }

    // 已复制进池，下载临时文件可以清理。
    QFile::remove(source);
    QDir(QFileInfo(source).absolutePath()).removeRecursively();
    showResult(true, tr("已下载并导入：%1").arg(QFileInfo(volumePath).fileName()));
    rebuildEntries();
}

void IsoLibraryPage::setDownloadActive(bool active)
{
    m_downloadActive = active;
    m_downloadButton->setEnabled(!active);
}

QString IsoLibraryPage::defaultPoolName() const
{
    QString pool = m_appConfig ? m_appConfig->poolDefault() : QString();
    if (pool.isEmpty())
        pool = m_poolCombo->currentData().toString();
    if (pool.isEmpty())
        pool = QStringLiteral("default");
    return pool;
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
            // 池内 ISO 没有「最近使用」记录时，用文件修改时间参与「清理未用」判定，
            // 否则导入过的镜像永远无法被清理。
            entry.modified = QFileInfo(volume.path).lastModified();
            m_entries.append(entry);
        }
    }

    applyRecents();
    // B5：排序下移到 applyEntryView（支持用户切换排序键）；此处只准备数据。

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
    rebuildSourceList();   // 1.3.4：先按 m_entries 重建左侧来源/池列表
    applyEntryView();      // B5：按当前搜索/来源/收藏/排序填充表格
}

void IsoLibraryPage::rebuildSourceList()
{
    if (!m_sourceList)
        return;
    const QString previous = currentSourceKey();

    QHash<QString, int> poolCounts;
    int dirCount = 0;
    for (const isolibrary::IsoEntry &entry : m_entries) {
        if (entry.poolName.isEmpty())
            ++dirCount;
        else
            poolCounts[entry.poolName] += 1;
    }
    // 收藏 / 最近使用只统计「库里确实存在」的项，避免显示虚高数字。
    const QStringList favorites = favoriteIsos();
    QSet<QString> recentPaths;
    for (const QString &value : recentValues()) {
        const QStringList parts = value.split(QLatin1Char('\t'));
        if (!parts.isEmpty() && !parts.at(0).isEmpty())
            recentPaths.insert(parts.at(0));
    }
    int favCount = 0;
    int recentCount = 0;
    for (const isolibrary::IsoEntry &entry : m_entries) {
        if (favorites.contains(entry.path))
            ++favCount;
        if (recentPaths.contains(entry.path))
            ++recentCount;
    }

    const QSignalBlocker blocker(m_sourceList);
    m_sourceList->clear();
    const auto addRow = [this](const QString &label, const QString &key) {
        auto *item = new QListWidgetItem(label, m_sourceList);
        item->setData(Qt::UserRole, key);
        item->setToolTip(label);
    };
    addRow(tr("全部 ISO（%1）").arg(m_entries.size()), QStringLiteral("all"));
    addRow(tr("收藏（%1）").arg(favCount), QStringLiteral("favorite"));
    addRow(tr("最近使用（%1）").arg(recentCount), QStringLiteral("recent"));
    QStringList poolNames = poolCounts.keys();
    poolNames.sort();
    for (const QString &poolName : poolNames)
        addRow(tr("池内 · %1（%2）").arg(poolName).arg(poolCounts.value(poolName)),
               QStringLiteral("pool:") + poolName);
    if (dirCount > 0)
        addRow(tr("扫描目录（%1）").arg(dirCount), QStringLiteral("dir"));

    int restore = -1;
    for (int i = 0; i < m_sourceList->count(); ++i) {
        if (m_sourceList->item(i)->data(Qt::UserRole).toString() == previous) {
            restore = i;
            break;
        }
    }
    m_sourceList->setCurrentRow(restore >= 0 ? restore : 0);
}

QString IsoLibraryPage::currentSourceKey() const
{
    if (!m_sourceList)
        return QStringLiteral("all");
    const QListWidgetItem *item = m_sourceList->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QStringLiteral("all");
}

void IsoLibraryPage::applyEntryView()
{
    const QString query = m_search->text().trimmed();
    const QString sourceKey = currentSourceKey();
    const QString source = sourceKey.startsWith(QStringLiteral("pool:"))
                               ? sourceKey.mid(5)
                               : QString();
    const QString sortBy = m_sortCombo->currentData().toString();
    const QStringList favorites = favoriteIsos();

    // 最近使用以 QSettings 记录为准（扫描项的 lastUsedAt 是文件修改时间，不可作依据）。
    QSet<QString> recentPaths;
    for (const QString &value : recentValues()) {
        const QStringList parts = value.split(QLatin1Char('\t'));
        if (!parts.isEmpty() && !parts.at(0).isEmpty())
            recentPaths.insert(parts.at(0));
    }

    // 记住当前选中 ISO 的路径（视图重排后按路径恢复选中）。
    QString selectedPath;
    const int curRow = m_table->currentRow();
    if (curRow >= 0 && m_table->item(curRow, 4))
        selectedPath = m_table->item(curRow, 4)->data(Qt::UserRole).toString();

    struct View { const isolibrary::IsoEntry *entry; int index; };
    QVector<View> shown;
    for (int i = 0; i < m_entries.size(); ++i) {
        const isolibrary::IsoEntry &entry = m_entries.at(i);
        if (!query.isEmpty()
            && !entry.fileName.contains(query, Qt::CaseInsensitive)
            && !entry.source.contains(query, Qt::CaseInsensitive)
            && !entry.path.contains(query, Qt::CaseInsensitive))
            continue;
        const bool fav = favorites.contains(entry.path);
        if (!source.isEmpty() && entry.poolName != source)
            continue;
        if (sourceKey == QStringLiteral("favorite") && !fav)
            continue;
        if (sourceKey == QStringLiteral("recent") && !recentPaths.contains(entry.path))
            continue;
        if (sourceKey == QStringLiteral("dir") && !entry.poolName.isEmpty())
            continue;
        shown.append({&entry, i});
    }

    std::stable_sort(shown.begin(), shown.end(), [&](const View &a, const View &b) {
        if (sortBy == QStringLiteral("name"))
            return a.entry->fileName.localeAwareCompare(b.entry->fileName) < 0;
        if (sortBy == QStringLiteral("size"))
            return a.entry->sizeBytes > b.entry->sizeBytes;
        return a.entry->lastUsedAt > b.entry->lastUsedAt;  // 最近使用
    });

    m_table->setRowCount(shown.size());
    int restoreRow = -1;
    for (int row = 0; row < shown.size(); ++row) {
        const View &v = shown.at(row);
        const isolibrary::IsoEntry &entry = *v.entry;
        if (entry.path == selectedPath)
            restoreRow = row;
        const bool fav = favorites.contains(entry.path);
        const QStringList cells{
            (fav ? QStringLiteral("★ ") : QString()) + entry.fileName,
            isolibrary::sizeText(entry.sizeBytes),
            entry.source,
            entry.lastUsedAt.isValid()
                ? entry.lastUsedAt.toString(QStringLiteral("yyyy-MM-dd HH:mm"))
                : QStringLiteral("-"),
            entry.path,
        };
        for (int column = 0; column < cells.size(); ++column) {
            auto *item = new QTableWidgetItem(cells.at(column));
            item->setData(Qt::UserRole,
                          column == 4 ? entry.path : QVariant(v.index));
            m_table->setItem(row, column, item);
        }
    }
    if (restoreRow >= 0)
        m_table->selectRow(restoreRow);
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

QStringList IsoLibraryPage::favoriteIsos() const
{
    QSettings settings;
    return settings.value(QLatin1String(FAVORITE_KEY)).toStringList();
}

void IsoLibraryPage::setFavoriteIsos(const QStringList &paths)
{
    QSettings settings;
    settings.setValue(QLatin1String(FAVORITE_KEY), paths);
}

void IsoLibraryPage::toggleFavorite()
{
    const int row = m_table->currentRow();
    if (row < 0 || !m_table->item(row, 4))
        return;
    const QString path = m_table->item(row, 4)->data(Qt::UserRole).toString();
    if (path.isEmpty())
        return;
    QStringList favorites = favoriteIsos();
    if (favorites.contains(path))
        favorites.removeAll(path);
    else
        favorites.append(path);
    setFavoriteIsos(favorites);
    rebuildSourceList();   // 1.3.4：收藏计数随左列表同步
    applyEntryView();
}

const isolibrary::IsoEntry *IsoLibraryPage::selectedEntry() const
{
    // B5：表格行是过滤/排序后的视图，按 UserRole 存的 m_entries 索引找回。
    const int row = m_table->currentRow();
    if (row < 0 || !m_table->item(row, 0))
        return nullptr;
    const int index = m_table->item(row, 0)->data(Qt::UserRole).toInt();
    if (index < 0 || index >= m_entries.size())
        return nullptr;
    return &m_entries.at(index);
}

void IsoLibraryPage::updateActions()
{
    const isolibrary::IsoEntry *entry = selectedEntry();
    m_mountButton->setEnabled(entry != nullptr && m_vmCombo->count() > 0);
    m_importButton->setEnabled(entry != nullptr && !entry->imported
                               && m_poolCombo->count() > 0);
    m_cleanupButton->setEnabled(!m_pools.isEmpty());
    const bool fav = entry && favoriteIsos().contains(entry->path);
    m_favoriteButton->setEnabled(entry != nullptr);
    m_favoriteButton->setChecked(fav);
    m_favoriteButton->setText(fav ? tr("取消收藏") : tr("收藏"));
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

    closeProgress();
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
    startImportToPool(m_poolCombo->currentData().toString(), path);
}

void IsoLibraryPage::startImportToPool(const QString &pool, const QString &path)
{
    if (!m_service)
        return;
    if (pool.isEmpty()) {
        showResult(false, tr("请先选择目标存储池。"));
        return;
    }

    closeProgress();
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
    closeProgress();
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

void IsoLibraryPage::closeProgress()
{
    if (!m_progress)
        return;
    QProgressDialog *dialog = m_progress;
    m_progress = nullptr;
    // 关闭进度框可能触发 canceled()，先断开避免误走取消清理。
    dialog->disconnect(this);
    dialog->close();
    dialog->deleteLater();
}

void IsoLibraryPage::showImportProgress(int percent, const QString &message)
{
    if (!m_progress)
        return;
    m_progress->setValue(qBound(0, percent, 100));
    // setValue 到最大值时进度框可能已自行关闭并销毁，QPointer 随之归零。
    if (!message.isEmpty() && m_progress)
        m_progress->setLabelText(message);
}
