#include "isocontroller.h"

#include "base/appconfig.h"
#include "base/errorl10n.h"
#include "base/helperclient.h"
#include "base/wizardlogic.h"
#include "base/isodownloader.h"
#include "base/libvirtservice.h"
#include "base/settingslogic.h"
#include "console/isocontrol.h"
#include "view/vmlistmodel.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QRegularExpression>
#include <QSettings>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>

namespace {

constexpr char FAVORITE_KEY[] = "iso/favorites";
constexpr char RECENT_KEY[] = "iso/recent";
constexpr char EXTRA_DIRS_KEY[] = "iso/extraDirs";
constexpr char SCAN_DIRS_INITIALIZED_KEY[] = "iso/scanDirsInitialized";
constexpr qint64 GiB = 1024LL * 1024 * 1024;
constexpr int RECENT_LIMIT = 10;
constexpr int SCAN_LIMIT = 200;

void appendSignatureField(QString *signature, const QString &value)
{
    signature->append(QString::number(value.size()));
    signature->append(QLatin1Char(':'));
    signature->append(value);
    signature->append(QLatin1Char(';'));
}

QString poolSignature(const QVector<libvirtdata::PoolDetail> &pools)
{
    QString signature;
    signature.reserve(256);
    for (const libvirtdata::PoolDetail &pool : pools) {
        appendSignatureField(&signature, pool.name);
        appendSignatureField(&signature, pool.path);
        signature.append(QString::number(pool.active));
        signature.append(QLatin1Char(';'));
        signature.append(QString::number(pool.autostart));
        signature.append(QLatin1Char(';'));
        signature.append(QString::number(pool.capacityGiB));
        signature.append(QLatin1Char(';'));
        signature.append(QString::number(pool.availableGiB));
        signature.append(QLatin1Char(';'));
        for (const libvirtdata::PoolVolumeInfo &volume : pool.volumes) {
            appendSignatureField(&signature, volume.name);
            appendSignatureField(&signature, volume.path);
            appendSignatureField(&signature, volume.format);
            signature.append(QString::number(volume.capacityGiB));
            signature.append(QLatin1Char(';'));
            signature.append(QString::number(volume.allocationGiB));
            signature.append(QLatin1Char(';'));
            for (const QString &user : volume.usedBy)
                appendSignatureField(&signature, user);
        }
        signature.append(QLatin1Char('|'));
    }
    return signature;
}

QStringList readStringList(const char *key)
{
    QSettings settings;
    return settings.value(QLatin1String(key)).toStringList();
}

void writeStringList(const char *key, const QStringList &values)
{
    QSettings settings;
    settings.setValue(QLatin1String(key), values);
}

} // namespace

IsoController::IsoController(LibvirtService *libvirt, AppConfig *config, QObject *parent)
    : QObject(parent)
    , m_libvirt(libvirt)
    , m_config(config)
    , m_favorites(readStringList(FAVORITE_KEY))
    , m_recentValues(readStringList(RECENT_KEY))
{
    rebuildRecents();
    if (m_libvirt) {
        connect(m_libvirt, &LibvirtService::poolsReady,
                this, &IsoController::onPoolsReady);
        connect(m_libvirt, &LibvirtService::snapshotReady,
                this, &IsoController::onSnapshotReady);
        connect(m_libvirt, &LibvirtService::domainDetailReady,
                this, &IsoController::onDomainDetailReady);
        connect(m_libvirt, &LibvirtService::importProgress,
                this, &IsoController::onImportProgress);
        connect(m_libvirt, &LibvirtService::isoImported,
                this, &IsoController::onIsoImported);
        connect(m_libvirt, &LibvirtService::operationFinished,
                this, &IsoController::onOperationFinished);
        connect(m_libvirt, &LibvirtService::readFailed,
                this, &IsoController::onReadFailed);
    }
    if (m_config) {
        // 首选项改动扫描目录后立即重新扫描（不再依赖用户手动「刷新」或切换标签）。
        connect(m_config, &AppConfig::changed, this, [this](const QString &key) {
            if (key == QLatin1String("isoScanDirs"))
                refresh();
        });
    }
}

IsoController::~IsoController()
{
    if (m_downloader)
        m_downloader->cancel();
}

void IsoController::setScanDirsOverride(const QStringList &dirs)
{
    m_scanOverride = dirs;
    m_scanOverrideActive = true;
}

void IsoController::clearScanDirsOverride()
{
    m_scanOverride.clear();
    m_scanOverrideActive = false;
}

QStringList IsoController::scanDirs() const
{
    if (m_scanOverrideActive)
        return m_scanOverride;
    const QStringList configured = m_config ? m_config->isoScanDirs() : QStringList();
    const QStringList legacy = readStringList(EXTRA_DIRS_KEY);
    QSettings settings;
    const bool initialized = settings.value(QLatin1String(SCAN_DIRS_INITIALIZED_KEY), false).toBool();
    // 唯一来源：配置列表（含显式删空）；首次运行才回退可见默认行，不再隐式追加默认目录。
    return settingslogic::effectiveScanDirs(configured, legacy,
                                            isolibrary::defaultScanDirs(), initialized);
}

QVariantList IsoController::pools() const
{
    QVariantList list;
    for (const libvirtdata::PoolDetail &pool : m_pools) {
        QVariantMap map;
        map.insert(QStringLiteral("name"), pool.name);
        map.insert(QStringLiteral("availableGiB"), pool.availableGiB);
        map.insert(QStringLiteral("capacityGiB"), pool.capacityGiB);
        list.append(map);
    }
    return list;
}

QStringList IsoController::poolNames() const
{
    QStringList names;
    for (const libvirtdata::PoolDetail &pool : m_pools)
        names << pool.name;
    return names;
}

QString IsoController::defaultPool() const
{
    const QString configured = m_config ? m_config->poolDefault() : QString();
    if (!m_poolsLoaded) {
        return configured.isEmpty() ? QStringLiteral("default") : configured;
    }
    return settingslogic::resolveDefaultPool(configured, poolNames());
}

QVariantList IsoController::targets() const
{
    QVariantList list;
    for (const libvirtdata::DomainInfo &domain : m_domains) {
        const bool known = m_detailCache.contains(domain.name);
        const DetailCache cache = m_detailCache.value(domain.name);
        const bool hasCdrom = known ? cache.hasCdrom : true;
        const vmstate::PowerState state = known ? cache.state : domain.state;
        QVariantMap map;
        map.insert(QStringLiteral("name"), domain.name);
        map.insert(QStringLiteral("stateKey"), VmListModel::stateKey(state));
        map.insert(QStringLiteral("known"), known);
        map.insert(QStringLiteral("hasCdrom"), hasCdrom);
        map.insert(QStringLiteral("canChangeMedia"),
                   console::canChangeMedia(hasCdrom, state));
        map.insert(QStringLiteral("mountedIso"),
                   m_mounted.value(domain.name, known ? cache.mountedIso : QString()));
        list.append(map);
    }
    return list;
}

void IsoController::setStatus(const QString &message)
{
    if (m_statusMessage == message)
        return;
    m_statusMessage = message;
    emit statusMessageChanged();
}

QString IsoController::reject(const QString &message)
{
    setStatus(message);
    emit actionRejected(message);
    return message;
}

void IsoController::rebuildRecents()
{
    m_recentPaths.clear();
    for (const QString &value : m_recentValues) {
        const QStringList parts = value.split(QLatin1Char('\t'));
        if (!parts.isEmpty() && !parts.at(0).isEmpty())
            m_recentPaths.insert(parts.at(0));
    }
}

void IsoController::recordRecent(const QString &path)
{
    if (path.isEmpty())
        return;
    QStringList values = readStringList(RECENT_KEY);
    const QString prefix = path + QLatin1Char('\t');
    for (int i = values.size() - 1; i >= 0; --i) {
        if (values.at(i).startsWith(prefix))
            values.removeAt(i);
    }
    values.prepend(QStringLiteral("%1\t%2")
                       .arg(path)
                       .arg(QDateTime::currentSecsSinceEpoch()));
    while (values.size() > RECENT_LIMIT)
        values.removeLast();
    writeStringList(RECENT_KEY, values);
    m_recentValues = values;
    rebuildRecents();
}

QString IsoController::categoryOf(const QString &fileName) const
{
    const QString lower = fileName.toLower();
    if (lower.contains(QStringLiteral("win")))
        return QStringLiteral("windows");
    static const QStringList linuxHints{
        QStringLiteral("linux"), QStringLiteral("ubuntu"), QStringLiteral("debian"),
        QStringLiteral("fedora"), QStringLiteral("centos"), QStringLiteral("rocky"),
        QStringLiteral("alma"), QStringLiteral("arch"), QStringLiteral("mint"),
        QStringLiteral("opensuse"), QStringLiteral("suse"), QStringLiteral("kali"),
        QStringLiteral("deepin"), QStringLiteral("uos"), QStringLiteral("kylin"),
        QStringLiteral("manjaro"), QStringLiteral("gentoo"), QStringLiteral("alpine"),
        QStringLiteral("redhat"), QStringLiteral("rhel"), QStringLiteral("openeuler"),
        QStringLiteral("anolis"), QStringLiteral("slackware"), QStringLiteral("zorin"),
    };
    for (const QString &hint : linuxHints) {
        if (lower.contains(hint))
            return QStringLiteral("linux");
    }
    return QStringLiteral("other");
}

bool IsoController::findView(const QString &path, EntryView *out) const
{
    for (const EntryView &view : m_views) {
        if (view.entry.path == path) {
            if (out)
                *out = view;
            return true;
        }
    }
    return false;
}

QVariantMap IsoController::viewToMap(const EntryView &view) const
{
    const isolibrary::IsoEntry &entry = view.entry;
    QVariantMap map;
    map.insert(QStringLiteral("path"), entry.path);
    map.insert(QStringLiteral("fileName"), entry.fileName);
    map.insert(QStringLiteral("sizeBytes"), entry.sizeBytes);
    map.insert(QStringLiteral("sizeText"), isolibrary::sizeText(entry.sizeBytes));
    map.insert(QStringLiteral("source"), entry.source);
    map.insert(QStringLiteral("poolName"), entry.poolName);
    map.insert(QStringLiteral("volumeName"), entry.volumeName);
    map.insert(QStringLiteral("imported"), entry.imported);
    map.insert(QStringLiteral("category"), view.category);
    map.insert(QStringLiteral("modifiedText"),
               entry.modified.isValid()
                   ? entry.modified.toString(QStringLiteral("yyyy-MM-dd HH:mm"))
                   : QStringLiteral("-"));
    map.insert(QStringLiteral("lastUsedText"),
               view.recent
                   ? entry.lastUsedAt.toString(QStringLiteral("yyyy-MM-dd HH:mm"))
                   : QStringLiteral("-"));
    map.insert(QStringLiteral("favorite"), view.favorite);
    map.insert(QStringLiteral("recent"), view.recent);
    map.insert(QStringLiteral("mounted"), !view.mountedDomains.isEmpty());
    map.insert(QStringLiteral("mountedIn"),
               view.mountedDomains.join(QStringLiteral("、")));
    QVariantList mounted;
    for (const QString &domain : view.mountedDomains)
        mounted << domain;
    map.insert(QStringLiteral("mountedDomains"), mounted);
    return map;
}

void IsoController::refreshInternal()
{
    QStringList warnings;
    const QStringList dirs = scanDirs();
    m_scanned = isolibrary::scanDirectories(dirs, SCAN_LIMIT, &warnings);
    m_warnings = warnings;

    // 每个生效扫描目录的实时状态：是否存在 + 第一层 .iso 数量（首选项 / 镜像库共用）。
    m_scanDirStatus.clear();
    for (const QString &dirPath : dirs) {
        QDir dir(dirPath);
        const bool exists = dir.exists();
        int isoCount = 0;
        if (exists) {
            isoCount = dir.entryList({QStringLiteral("*.iso"), QStringLiteral("*.ISO")},
                                     QDir::Files | QDir::Readable).size();
        }
        QVariantMap status;
        status.insert(QStringLiteral("path"), dirPath);
        status.insert(QStringLiteral("exists"), exists);
        status.insert(QStringLiteral("isoCount"), isoCount);
        m_scanDirStatus.append(status);
    }
    emit scanDirStatusChanged();

    m_allEntries.clear();
    QSet<QString> seen;
    for (const isolibrary::IsoEntry &entry : m_scanned) {
        if (seen.contains(entry.path))
            continue;
        seen.insert(entry.path);
        m_allEntries.append(entry);
    }
    for (const libvirtdata::PoolDetail &pool : m_pools) {
        for (const libvirtdata::PoolVolumeInfo &volume : pool.volumes) {
            if (!volume.name.endsWith(QStringLiteral(".iso"), Qt::CaseInsensitive))
                continue;
            if (seen.contains(volume.path))
                continue;
            seen.insert(volume.path);
            isolibrary::IsoEntry entry;
            entry.fileName = volume.name;
            entry.path = volume.path;
            entry.source = QStringLiteral("池内");
            entry.volumeName = volume.name;
            entry.poolName = pool.name;
            entry.sizeBytes = volume.capacityGiB * GiB;
            entry.imported = true;
            entry.modified = QFileInfo(volume.path).lastModified();
            m_allEntries.append(entry);
        }
    }
    // 最近使用时间戳覆盖（仅 QSettings 记录项）。
    QHash<QString, QDateTime> recents;
    for (const QString &value : m_recentValues) {
        const QStringList parts = value.split(QLatin1Char('\t'));
        if (parts.size() != 2)
            continue;
        recents.insert(parts.at(0),
                       QDateTime::fromSecsSinceEpoch(parts.at(1).toLongLong()));
    }
    for (isolibrary::IsoEntry &entry : m_allEntries) {
        const auto it = recents.constFind(entry.path);
        if (it != recents.constEnd())
            entry.lastUsedAt = it.value();
    }
    m_loaded = true;
    rebuildViews();
    rebuildVisible();
}

void IsoController::rebuildViews()
{
    m_views.clear();
    for (const isolibrary::IsoEntry &entry : m_allEntries) {
        EntryView view;
        view.entry = entry;
        view.favorite = m_favorites.contains(entry.path);
        view.recent = m_recentPaths.contains(entry.path);
        view.category = categoryOf(entry.fileName);
        for (auto it = m_mounted.constBegin(); it != m_mounted.constEnd(); ++it) {
            if (it.value() == entry.path)
                view.mountedDomains << it.key();
        }
        view.mountedDomains.sort();
        m_views.append(view);
    }

    m_entriesCache.clear();
    int favCount = 0;
    int recentCount = 0;
    int windowsCount = 0;
    int linuxCount = 0;
    int dirCount = 0;
    QHash<QString, int> poolCounts;
    for (const EntryView &view : m_views) {
        m_entriesCache.append(viewToMap(view));
        if (view.favorite)
            ++favCount;
        if (view.recent)
            ++recentCount;
        if (view.category == QLatin1String("windows"))
            ++windowsCount;
        else if (view.category == QLatin1String("linux"))
            ++linuxCount;
        if (view.entry.poolName.isEmpty())
            ++dirCount;
        else
            poolCounts[view.entry.poolName] += 1;
    }

    m_chipsCache.clear();
    const auto addChip = [this](const QString &key, int count, const QString &poolName) {
        QVariantMap chip;
        chip.insert(QStringLiteral("key"), key);
        chip.insert(QStringLiteral("count"), count);
        if (!poolName.isEmpty())
            chip.insert(QStringLiteral("poolName"), poolName);
        m_chipsCache.append(chip);
    };
    addChip(QStringLiteral("all"), m_views.size(), QString());
    addChip(QStringLiteral("favorite"), favCount, QString());
    addChip(QStringLiteral("recent"), recentCount, QString());
    addChip(QStringLiteral("windows"), windowsCount, QString());
    addChip(QStringLiteral("linux"), linuxCount, QString());
    if (dirCount > 0)
        addChip(QStringLiteral("dir"), dirCount, QString());
    QStringList poolNames = poolCounts.keys();
    poolNames.sort();
    for (const QString &poolName : poolNames)
        addChip(QStringLiteral("pool:") + poolName, poolCounts.value(poolName), poolName);

    emit entriesChanged();
}

void IsoController::rebuildVisible()
{
    const QString query = m_query.trimmed();
    const QString key = m_sourceFilter;
    const QString poolFilter =
        key.startsWith(QStringLiteral("pool:")) ? key.mid(5) : QString();

    QVector<const EntryView *> shown;
    for (const EntryView &view : m_views) {
        const isolibrary::IsoEntry &entry = view.entry;
        if (!query.isEmpty()
            && !entry.fileName.contains(query, Qt::CaseInsensitive)
            && !entry.source.contains(query, Qt::CaseInsensitive)
            && !entry.path.contains(query, Qt::CaseInsensitive))
            continue;
        if (key.isEmpty() || key == QLatin1String("all")) {
            // 全部
        } else if (key == QLatin1String("favorite")) {
            if (!view.favorite)
                continue;
        } else if (key == QLatin1String("recent")) {
            if (!view.recent)
                continue;
        } else if (key == QLatin1String("windows")) {
            if (view.category != QLatin1String("windows"))
                continue;
        } else if (key == QLatin1String("linux")) {
            if (view.category != QLatin1String("linux"))
                continue;
        } else if (key == QLatin1String("dir")) {
            if (!entry.poolName.isEmpty())
                continue;
        } else if (!poolFilter.isEmpty()) {
            if (entry.poolName != poolFilter)
                continue;
        } else {
            continue; // 未知筛选键：空结果，避免误导为全部
        }
        shown.append(&view);
    }

    std::stable_sort(shown.begin(), shown.end(),
                     [this](const EntryView *a, const EntryView *b) {
        if (m_sortBy == QLatin1String("name"))
            return a->entry.fileName.localeAwareCompare(b->entry.fileName) < 0;
        if (m_sortBy == QLatin1String("size"))
            return a->entry.sizeBytes > b->entry.sizeBytes;
        // 最近使用：最近使用记录优先，其次按修改时间倒序。
        const QDateTime da = a->entry.lastUsedAt.isValid() ? a->entry.lastUsedAt
                                                           : a->entry.modified;
        const QDateTime db = b->entry.lastUsedAt.isValid() ? b->entry.lastUsedAt
                                                           : b->entry.modified;
        return da > db;
    });

    m_visibleCache.clear();
    bool selectedVisible = false;
    for (const EntryView *view : shown) {
        m_visibleCache.append(viewToMap(*view));
        if (view->entry.path == m_selectedPath)
            selectedVisible = true;
    }
    Q_UNUSED(selectedVisible);

    // 选中项保持；若已不存在（刷新后消失）则回退到当前可见首项。
    const bool selectionExists = findView(m_selectedPath) || m_selectedPath.isEmpty();
    bool selectionChanged = false;
    if (!selectionExists || (m_selectedPath.isEmpty() && !shown.isEmpty())) {
        const QString next = shown.isEmpty() ? QString() : shown.first()->entry.path;
        if (next != m_selectedPath) {
            m_selectedPath = next;
            selectionChanged = true;
            m_sha256.clear();
            m_sha256State = QStringLiteral("idle");
            emit sha256Changed();
        }
    }
    emit visibleEntriesChanged();
    if (selectionChanged)
        emit selectedChanged();
    updateSelected();
}

void IsoController::updateSelected()
{
    QVariantMap map;
    EntryView view;
    if (!m_selectedPath.isEmpty() && findView(m_selectedPath, &view))
        map = viewToMap(view);
    if (map == m_selectedCache)
        return;
    m_selectedCache = map;
    emit selectedChanged();
}

void IsoController::refresh()
{
    refreshInternal();
    // 池列表只在显式刷新时请求一次；onPoolsReady 不再回环请求，避免无限刷新。
    if (m_libvirt)
        m_libvirt->requestPools();
    QString status = QStringLiteral("共 %1 个 ISO").arg(m_views.size());
    if (!m_warnings.isEmpty())
        status += QStringLiteral("；%1").arg(m_warnings.join(QStringLiteral("；")));
    setStatus(status);
}

void IsoController::setSourceFilter(const QString &key)
{
    if (m_sourceFilter == key)
        return;
    m_sourceFilter = key;
    emit viewChanged();
    rebuildVisible();
}

void IsoController::setQuery(const QString &text)
{
    if (m_query == text)
        return;
    m_query = text;
    emit viewChanged();
    rebuildVisible();
}

void IsoController::setSortBy(const QString &key)
{
    if (m_sortBy == key)
        return;
    m_sortBy = key;
    emit viewChanged();
    rebuildVisible();
}

void IsoController::select(const QString &path)
{
    QString next = path;
    if (!next.isEmpty() && !findView(next))
        next.clear();
    if (m_selectedPath == next)
        return;
    m_selectedPath = next;
    m_sha256.clear();
    m_sha256State = QStringLiteral("idle");
    emit sha256Changed();
    emit selectedChanged();
    updateSelected();
}

QString IsoController::toggleFavorite(const QString &path)
{
    if (path.isEmpty() || !findView(path))
        return reject(QStringLiteral("ISO 不存在：%1").arg(path));
    m_favorites = readStringList(FAVORITE_KEY);
    const bool wasFavorite = m_favorites.contains(path);
    if (wasFavorite)
        m_favorites.removeAll(path);
    else
        m_favorites.append(path);
    writeStringList(FAVORITE_KEY, m_favorites);
    rebuildViews();
    rebuildVisible();
    setStatus(wasFavorite ? QStringLiteral("已取消收藏：%1").arg(path)
                          : QStringLiteral("已收藏：%1").arg(path));
    return QString();
}

QString IsoController::importIso(const QString &path, const QString &poolName)
{
    const QString source = path.trimmed();
    if (source.isEmpty())
        return reject(QStringLiteral("请选择要导入的 ISO 文件。"));
    const QFileInfo info(source);
    if (!info.exists() || !info.isFile())
        return reject(QStringLiteral("ISO 不存在：%1").arg(source));
    const QString pool = poolName.trimmed();
    if (pool.isEmpty())
        return reject(QStringLiteral("请先选择目标存储池。"));
    if (!poolNames().contains(pool))
        return reject(QStringLiteral("目标存储池不存在：%1").arg(pool));
    if (m_importing)
        return reject(QStringLiteral("已有导入任务在进行。"));
    EntryView view;
    if (findView(info.absoluteFilePath(), &view) && view.entry.imported)
        return reject(QStringLiteral("该 ISO 已在存储池中，无需重复导入。"));

    recordRecent(info.absoluteFilePath());
    m_importing = true;
    m_importPercent = 0;
    emit progressChanged();
    setStatus(QStringLiteral("正在导入 ISO…"));
    if (m_libvirt)
        m_libvirt->importIso(pool, info.absoluteFilePath());
    emit actionDispatched(QStringLiteral("importIso"),
                          QVariantList{pool, info.absoluteFilePath()});
    rebuildViews();
    rebuildVisible();
    return QString();
}

void IsoController::ensureDownloader()
{
    if (m_downloader)
        return;
    m_downloader = new IsoDownloader(this);
    connect(m_downloader, &IsoDownloader::progress,
            this, &IsoController::onDownloadProgress);
    connect(m_downloader, &IsoDownloader::finished,
            this, &IsoController::onDownloadFinished);
}

QString IsoController::downloadFromUrl(const QString &url, const QString &sha256,
                                       const QString &fileName)
{
    const QString trimmedUrl = url.trimmed();
    if (!downloadlogic::isSupportedUrl(trimmedUrl))
        return reject(QStringLiteral("请输入以 http:// 或 https:// 开头的地址（不能包含空格）。"));
    const QString sha = sha256.trimmed();
    if (!sha.isEmpty()) {
        static const QRegularExpression hex64(QStringLiteral("^[0-9a-fA-F]{64}$"));
        if (!hex64.match(sha).hasMatch())
            return reject(QStringLiteral("SHA-256 必须是 64 位十六进制字符串。"));
    }
    if (m_downloading)
        return reject(QStringLiteral("已有下载任务在进行。"));
    ensureDownloader();
    if (!m_downloader->aria2Available())
        return reject(QStringLiteral("未检测到 aria2c，请先安装 aria2 软件包。"));

    QString name = fileName.trimmed();
    if (name.isEmpty())
        name = downloadlogic::suggestedFileName(trimmedUrl);
    m_downloading = true;
    m_downloadPercent = 0;
    m_downloadCancelled = false;
    m_downloadText = QStringLiteral("正在准备下载 %1…").arg(name);
    emit progressChanged();
    setStatus(m_downloadText);
    m_downloader->start(trimmedUrl, sha, name);
    emit actionDispatched(QStringLiteral("downloadIso"),
                          QVariantList{trimmedUrl, sha, name});
    return QString();
}

void IsoController::cancelDownload()
{
    if (!m_downloading)
        return;
    m_downloadCancelled = true;
    if (m_downloader)
        m_downloader->cancel();
    m_downloading = false;
    m_downloadPercent = 0;
    m_downloadText.clear();
    emit progressChanged();
    setStatus(QStringLiteral("已取消下载。"));
}

void IsoController::computeSha256()
{
    if (m_selectedPath.isEmpty()) {
        reject(QStringLiteral("请先选择 ISO 文件。"));
        return;
    }
    if (m_sha256State == QLatin1String("working"))
        return;
    const QString path = m_selectedPath;
    m_sha256.clear();
    m_sha256State = QStringLiteral("working");
    emit sha256Changed();

    auto *watcher = new QFutureWatcher<QPair<bool, QString>>(this);
    connect(watcher, &QFutureWatcher<QPair<bool, QString>>::finished, this,
            [this, watcher, path]() {
        const QPair<bool, QString> result = watcher->result();
        watcher->deleteLater();
        if (path != m_selectedPath)
            return; // 已切换选中项，丢弃过期结果
        if (result.first) {
            m_sha256 = result.second;
            m_sha256State = QStringLiteral("done");
        } else {
            m_sha256.clear();
            m_sha256State = QStringLiteral("error");
        }
        emit sha256Changed();
    });
    watcher->setFuture(QtConcurrent::run([path]() -> QPair<bool, QString> {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            return {false, QString()};
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if (!hash.addData(&file))
            return {false, QString()};
        return {true, QString::fromLatin1(hash.result().toHex())};
    }));
}

void IsoController::refreshTargets()
{
    for (const libvirtdata::DomainInfo &domain : m_domains) {
        if (m_libvirt)
            m_libvirt->requestDomainDetail(domain.name);
    }
    emit targetsChanged();
}

QVariantList IsoController::mediaCandidates(const QString &query) const
{
    const QVector<console::IsoCandidate> all =
        console::collectIsoCandidates(m_scanned, m_pools);
    const QVector<console::IsoCandidate> filtered =
        console::filterIsoCandidates(all, query);
    QHash<QString, QString> sizeByPath;
    for (const isolibrary::IsoEntry &entry : m_allEntries)
        sizeByPath.insert(entry.path, isolibrary::sizeText(entry.sizeBytes));
    QVariantList list;
    for (const console::IsoCandidate &candidate : filtered) {
        QVariantMap map;
        map.insert(QStringLiteral("path"), candidate.path);
        map.insert(QStringLiteral("fileName"), candidate.fileName);
        map.insert(QStringLiteral("source"), candidate.source);
        map.insert(QStringLiteral("label"),
                   console::candidateLabel(candidate));
        map.insert(QStringLiteral("sizeText"), sizeByPath.value(candidate.path));
        list.append(map);
    }
    return list;
}

QString IsoController::mountedDomain(const QString &path) const
{
    for (auto it = m_mounted.constBegin(); it != m_mounted.constEnd(); ++it) {
        if (it.value() == path)
            return it.key();
    }
    return QString();
}

QString IsoController::insertIso(const QString &domain, const QString &isoPath)
{
    const libvirtdata::DomainInfo *target = nullptr;
    for (const libvirtdata::DomainInfo &info : m_domains) {
        if (info.name == domain) {
            target = &info;
            break;
        }
    }
    if (!target)
        return reject(QStringLiteral("虚拟机不存在：%1").arg(domain));
    const QFileInfo isoInfo(isoPath);
    if (isoPath.isEmpty() || !isoInfo.exists())
        return reject(QStringLiteral("ISO 不存在：%1").arg(isoPath));

    const bool known = m_detailCache.contains(domain);
    const DetailCache cache = m_detailCache.value(domain);
    const bool hasCdrom = known ? cache.hasCdrom : true;
    const vmstate::PowerState state = known ? cache.state : target->state;
    if (known && !hasCdrom)
        return reject(QStringLiteral("虚拟机「%1」没有光驱设备（CD/DVD），无法插入 ISO。")
                          .arg(domain));
    if (!console::canChangeMedia(hasCdrom, state))
        return reject(QStringLiteral("当前虚拟机状态不支持更换介质。"));

    if (m_libvirt)
        m_libvirt->changeMedia(domain, isoInfo.absoluteFilePath());
    m_mounted.insert(domain, isoInfo.absoluteFilePath());
    if (known) {
        DetailCache updated = cache;
        updated.mountedIso = isoInfo.absoluteFilePath();
        m_detailCache.insert(domain, updated);
    }
    EntryView mountedView;
    if (findView(isoInfo.absoluteFilePath(), &mountedView))
        recordRecent(isoInfo.absoluteFilePath());
    rebuildViews();
    rebuildVisible();
    setStatus(QStringLiteral("已将「%1」插入到「%2」的光驱")
                  .arg(isoInfo.fileName(), domain));
    emit actionDispatched(QStringLiteral("changeMedia"),
                          QVariantList{domain, isoInfo.absoluteFilePath()});
    return QString();
}

QString IsoController::ejectIso(const QString &domain)
{
    const libvirtdata::DomainInfo *target = nullptr;
    for (const libvirtdata::DomainInfo &info : m_domains) {
        if (info.name == domain) {
            target = &info;
            break;
        }
    }
    if (!target)
        return reject(QStringLiteral("虚拟机不存在：%1").arg(domain));
    const bool known = m_detailCache.contains(domain);
    if (known && !m_detailCache.value(domain).hasCdrom)
        return reject(QStringLiteral("虚拟机「%1」没有光驱设备（CD/DVD）。").arg(domain));

    if (m_libvirt)
        m_libvirt->ejectMedia(domain);
    m_mounted.remove(domain);
    if (known) {
        DetailCache updated = m_detailCache.value(domain);
        updated.mountedIso.clear();
        m_detailCache.insert(domain, updated);
    }
    rebuildViews();
    rebuildVisible();
    setStatus(QStringLiteral("已弹出「%1」的光驱").arg(domain));
    emit actionDispatched(QStringLiteral("ejectMedia"), QVariantList{domain});
    return QString();
}

QVariantList IsoController::cleanupCandidates(int days) const
{
    const int daysUnused = days > 0 ? days : 1;
    const QVector<isolibrary::IsoEntry> candidates =
        isolibrary::cleanupCandidates(m_allEntries, QDateTime::currentDateTime(), daysUnused);
    QVariantList list;
    for (const isolibrary::IsoEntry &entry : candidates) {
        if (entry.poolName.isEmpty())
            continue;
        QVariantMap map;
        map.insert(QStringLiteral("poolName"), entry.poolName);
        map.insert(QStringLiteral("volumeName"), entry.volumeName);
        map.insert(QStringLiteral("fileName"), entry.fileName);
        map.insert(QStringLiteral("label"),
                   QStringLiteral("%1（池 %2）").arg(entry.fileName, entry.poolName));
        list.append(map);
    }
    return list;
}

QString IsoController::deleteIsoVolume(const QString &poolName, const QString &volumeName)
{
    const QString pool = poolName.trimmed();
    const QString volume = volumeName.trimmed();
    if (volume.isEmpty())
        return reject(QStringLiteral("请选择要删除的 ISO 卷。"));
    if (!poolNames().contains(pool))
        return reject(QStringLiteral("目标存储池不存在：%1").arg(pool));
    m_pendingDeleteVolume = volume;
    setStatus(QStringLiteral("正在删除 ISO 卷：%1").arg(volume));
    if (m_libvirt)
        m_libvirt->deleteIsoVolume(pool, volume);
    emit actionDispatched(QStringLiteral("deleteIsoVolume"), QVariantList{pool, volume});
    return QString();
}

void IsoController::onPoolsReady(QVector<libvirtdata::PoolDetail> pools)
{
    // 相同池数据不重复扫描；否则 refreshInternal → requestPools → poolsReady 会自触发。
    if (m_poolsLoaded && poolSignature(pools) == poolSignature(m_pools))
        return;
    m_pools = pools;
    m_poolsLoaded = true;
    emit poolsChanged();
    if (m_loaded) {
        refreshInternal();
    }
}

void IsoController::onSnapshotReady(const libvirtdata::Snapshot &snapshot)
{
    m_domains = snapshot.domains;
    emit targetsChanged();
}

void IsoController::onDomainDetailReady(const QString &name, libvirtdata::DomainDetail detail)
{
    DetailCache cache;
    cache.state = detail.state;
    for (const libvirtdata::DiskInfo &disk : detail.disks) {
        if (disk.device != QLatin1String("cdrom"))
            continue;
        cache.hasCdrom = true;
        if (!disk.path.isEmpty())
            cache.mountedIso = disk.path;
    }
    m_detailCache.insert(name, cache);
    bool mountedChanged = false;
    if (!cache.mountedIso.isEmpty()) {
        if (m_mounted.value(name) != cache.mountedIso) {
            m_mounted.insert(name, cache.mountedIso);
            mountedChanged = true;
        }
    } else if (m_mounted.contains(name)) {
        m_mounted.remove(name);
        mountedChanged = true;
    }
    if (mountedChanged) {
        rebuildViews();
        rebuildVisible();
    }
    emit targetsChanged();
}

void IsoController::onImportProgress(int percent, const QString &message)
{
    if (!m_importing)
        return;
    m_importPercent = qBound(0, percent, 100);
    emit progressChanged();
    if (!message.isEmpty())
        setStatus(message);
}

void IsoController::onIsoImported(bool ok, const QString &sourcePath, const QString &volumePath)
{
    if (!m_importing && !m_downloadImporting) {
        if (ok) {
            refreshInternal();
            if (m_libvirt)
                m_libvirt->requestPools();
        }
        return;
    }
    const bool fromDownload = m_downloadImporting && sourcePath == m_pendingImportPath;
    m_importing = false;
    m_downloadImporting = false;
    m_pendingImportPath.clear();
    m_importPercent = ok ? 100 : 0;
    emit progressChanged();

    if (ok) {
        QString message;
        if (fromDownload) {
            if (!volumePath.isEmpty()) {
                QFile::remove(sourcePath);
                QDir(QFileInfo(sourcePath).absolutePath()).removeRecursively();
            }
            message = QStringLiteral("已下载并导入：%1")
                          .arg(QFileInfo(volumePath.isEmpty() ? sourcePath : volumePath)
                                   .fileName());
        } else {
            message = QStringLiteral("已导入 ISO：%1")
                          .arg(QFileInfo(volumePath.isEmpty() ? sourcePath : volumePath)
                                   .fileName());
        }
        refreshInternal();
        if (m_libvirt)
            m_libvirt->requestPools();
        setStatus(message);
    } else {
        const QString message = fromDownload
            ? QStringLiteral("导入失败，下载文件保留在：%1").arg(sourcePath)
            : QStringLiteral("导入失败：%1").arg(sourcePath);
        reject(message);
    }
}

void IsoController::onDownloadProgress(downloadlogic::DownloadProgress progress)
{
    if (!m_downloading)
        return;
    m_downloadPercent = qBound(0, progress.percent, 100);
    m_downloadText = QStringLiteral("正在下载：%1% · %2")
                         .arg(progress.percent)
                         .arg(progress.speed);
    emit progressChanged();
    setStatus(m_downloadText);
}

void IsoController::onDownloadFinished(bool ok, const QString &filePath, const QString &error)
{
    if (!m_downloading)
        return;
    const bool cancelled = m_downloadCancelled;
    m_downloading = false;
    m_downloadPercent = 0;
    m_downloadText.clear();
    m_downloadCancelled = false;
    emit progressChanged();

    if (!ok) {
        if (cancelled) {
            setStatus(QStringLiteral("已取消下载。"));
        } else {
            reject(error.isEmpty() ? QStringLiteral("下载失败") : error);
        }
        return;
    }
    const QString pool = defaultPool();
    if (pool.isEmpty()) {
        setStatus(QStringLiteral("没有可用的存储池，已下载文件保存在：%1").arg(filePath));
        return;
    }
    m_pendingImportPath = filePath;
    m_downloadImporting = true;
    m_importing = true;
    m_importPercent = 0;
    m_downloadText = QStringLiteral("正在导入 ISO…");
    emit progressChanged();
    setStatus(m_downloadText);
    if (m_libvirt)
        m_libvirt->importIso(pool, filePath);
    emit actionDispatched(QStringLiteral("importIso"), QVariantList{pool, filePath});
}

void IsoController::onOperationFinished(bool ok, const QString &message)
{
    if (m_pendingDeleteVolume.isEmpty())
        return;
    const QString volume = m_pendingDeleteVolume;
    m_pendingDeleteVolume.clear();
    if (ok) {
        refreshInternal();
        if (m_libvirt)
            m_libvirt->requestPools();
        setStatus(message.isEmpty() ? QStringLiteral("已删除 ISO 卷：%1").arg(volume)
                                    : message);
    } else {
        const errorl10n::Result translated = errorl10n::translate(message);
        reject(translated.message);
    }
}

void IsoController::onReadFailed(const QString &target, const QString &message)
{
    if (target != QStringLiteral("存储池"))
        return;
    const QString text = QStringLiteral("%1读取失败：%2").arg(target, message);
    setStatus(text);
    emit actionRejected(text);
}

QVariantMap IsoController::inspectIsoDrop(const QVariantList &urls) const
{
    QList<QUrl> list;
    for (const QVariant &v : urls) {
        QUrl url = v.toUrl();
        if (!url.isValid())
            url = QUrl(v.toString());
        list << url;
    }
    const QString err = wizardlogic::dropIsoError(list);
    QVariantMap out;
    out.insert(QStringLiteral("ok"), err.isEmpty());
    out.insert(QStringLiteral("error"), err);
    out.insert(QStringLiteral("path"), err.isEmpty() ? list.constFirst().toLocalFile() : QString());
    return out;
}

QVariantMap IsoController::checkIsoAccess(const QString &path) const
{
    const isoaccess::AccessInfo info = isoaccess::inspect(path);
    QVariantMap map;
    map.insert(QStringLiteral("path"), info.path);
    map.insert(QStringLiteral("exists"), info.exists);
    map.insert(QStringLiteral("isIso"), info.isIso);
    map.insert(QStringLiteral("readable"), info.accessible);
    map.insert(QStringLiteral("qemuUser"), info.qemuUser);
    map.insert(QStringLiteral("requiresAdmin"), info.requiresAdmin);
    map.insert(QStringLiteral("message"), isoaccess::errorText(info));
    map.insert(QStringLiteral("summary"), isoaccess::permissionSummary(info));
    return map;
}

void IsoController::grantIsoAccess(const QString &path)
{
    if (m_isoGranting)
        return;
    const isoaccess::AccessInfo info = isoaccess::inspect(path);
    if (info.accessible) {
        emit isoAccessFinished(info.path, true, QString());
        return;
    }
    if (!info.exists || !info.isIso) {
        emit isoAccessFinished(info.path, false, isoaccess::errorText(info));
        return;
    }
    if (!info.requiresAdmin) {
        QString err;
        if (!isoaccess::grantUnprivileged(info, &err)) {
            emit isoAccessFinished(info.path, false,
                                   err.isEmpty() ? QStringLiteral("授权失败") : err);
            return;
        }
        const isoaccess::AccessInfo after = isoaccess::inspect(info.path);
        if (after.accessible) {
            emit isoAccessFinished(info.path, true, QString());
        } else {
            emit isoAccessFinished(
                info.path, false,
                QStringLiteral("已设置 ACL，但 QEMU 仍无法读取（可能受 AppArmor 或挂载限制）"));
        }
        return;
    }
    if (!m_isoAccessHelper) {
        m_isoAccessHelper = new HelperClient(this);
        connect(m_isoAccessHelper, &HelperClient::finished, this,
                [this](HelperClient::Result result, const QString &output, const QString &error) {
                    Q_UNUSED(output)
                    if (!m_isoGranting)
                        return;
                    m_isoGranting = false;
                    const QString grantedPath = m_isoGrantPath;
                    m_isoGrantPath.clear();
                    if (result == HelperClient::Result::Cancelled) {
                        emit isoAccessFinished(grantedPath, false,
                                               QStringLiteral("已取消授权，QEMU 仍无法读取该 ISO。"));
                        return;
                    }
                    if (result == HelperClient::Result::Failed) {
                        emit isoAccessFinished(
                            grantedPath, false,
                            error.isEmpty() ? QStringLiteral("授权失败，请检查系统 ACL 支持或安全策略。")
                                            : error);
                        return;
                    }
                    const isoaccess::AccessInfo after = isoaccess::inspect(grantedPath);
                    if (after.accessible) {
                        emit isoAccessFinished(grantedPath, true, QString());
                    } else {
                        emit isoAccessFinished(
                            grantedPath, false,
                            QStringLiteral("已设置 ACL，但 QEMU 仍无法读取（可能受 AppArmor 或挂载限制）"));
                    }
                });
    }
    m_isoGranting = true;
    m_isoGrantPath = info.path;
    if (!m_isoAccessHelper->grantIsoAccess(info.path)) {
        m_isoGranting = false;
        m_isoGrantPath.clear();
        emit isoAccessFinished(info.path, false, QStringLiteral("无法启动系统授权助手"));
    }
}
