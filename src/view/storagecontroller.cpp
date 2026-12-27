#include "storagecontroller.h"

#include "base/appconfig.h"
#include "base/errorl10n.h"
#include "base/libvirtservice.h"
#include "base/poolpolicy.h"
#include "base/settingslogic.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStorageInfo>

#include <unistd.h>

namespace {

constexpr char FAVORITE_KEY[] = "storage/favoritePools";

QString formatFreeSpace(qint64 bytes)
{
    constexpr double GiB = 1024.0 * 1024.0 * 1024.0;
    constexpr double MiB = 1024.0 * 1024.0;
    if (bytes >= qint64(GiB))
        return QString::number(double(bytes) / GiB, 'f', 1) + QStringLiteral(" GiB");
    if (bytes >= qint64(MiB))
        return QString::number(double(bytes) / MiB, 'f', 1) + QStringLiteral(" MiB");
    return QString::number(bytes / 1024) + QStringLiteral(" KiB");
}

QStringList readFavorites()
{
    QSettings settings;
    return settings.value(QLatin1String(FAVORITE_KEY)).toStringList();
}

void writeFavorites(const QStringList &names)
{
    QSettings settings;
    settings.setValue(QLatin1String(FAVORITE_KEY), names);
}

} // namespace

StorageController::StorageController(LibvirtService *libvirt, AppConfig *config, QObject *parent)
    : QObject(parent)
    , m_libvirt(libvirt)
    , m_config(config)
    , m_favorites(readFavorites())
{
    if (m_libvirt) {
        connect(m_libvirt, &LibvirtService::poolsReady,
                this, &StorageController::onPoolsReady);
        connect(m_libvirt, &LibvirtService::operationFinished,
                this, &StorageController::onOperationFinished);
        connect(m_libvirt, &LibvirtService::readFailed,
                this, &StorageController::onReadFailed);
    }
}

QVariantList StorageController::pools() const
{
    QVariantList list;
    for (const libvirtdata::PoolDetail &pool : m_pools) {
        int referenced = 0;
        for (const libvirtdata::PoolVolumeInfo &volume : pool.volumes) {
            if (!volume.usedBy.isEmpty())
                ++referenced;
        }
        const qint64 usedGiB = qMax<qint64>(0, pool.capacityGiB - pool.availableGiB);
        const qint64 rawPercent =
            pool.capacityGiB > 0 ? usedGiB * 100 / pool.capacityGiB : 0;
        const int usagePercent = int(qBound<qint64>(qint64(0), rawPercent, qint64(100)));
        QVariantMap map;
        map.insert(QStringLiteral("name"), pool.name);
        map.insert(QStringLiteral("path"), pool.path);
        map.insert(QStringLiteral("active"), pool.active);
        map.insert(QStringLiteral("autostart"), pool.autostart);
        map.insert(QStringLiteral("capacityGiB"), pool.capacityGiB);
        map.insert(QStringLiteral("availableGiB"), pool.availableGiB);
        map.insert(QStringLiteral("usedGiB"), usedGiB);
        map.insert(QStringLiteral("usagePercent"), usagePercent);
        map.insert(QStringLiteral("volumeCount"), pool.volumes.size());
        map.insert(QStringLiteral("referencedCount"), referenced);
        map.insert(QStringLiteral("isDefault"), pool.name == m_defaultPool);
        map.insert(QStringLiteral("favorite"), m_favorites.contains(pool.name));
        map.insert(QStringLiteral("usageSummary"), poolpolicy::usageSummary(pool));
        map.insert(QStringLiteral("deleteBlocker"), poolpolicy::deleteBlocker(pool));
        list.append(map);
    }
    return list;
}

int StorageController::poolCount() const
{
    return m_pools.size();
}

void StorageController::setSelectedName(const QString &name)
{
    select(name);
}

QVariantMap StorageController::selected() const
{
    const libvirtdata::PoolDetail *pool = findPool(m_selectedName);
    if (!pool)
        return QVariantMap();
    for (const QVariant &v : pools()) {
        const QVariantMap map = v.toMap();
        if (map.value(QStringLiteral("name")).toString() == pool->name)
            return map;
    }
    return QVariantMap();
}

QVariantList StorageController::volumes() const
{
    QVariantList list;
    const libvirtdata::PoolDetail *pool = findPool(m_selectedName);
    if (!pool)
        return list;
    for (const libvirtdata::PoolVolumeInfo &volume : pool->volumes) {
        QVariantMap map;
        map.insert(QStringLiteral("name"), volume.name);
        map.insert(QStringLiteral("format"), volume.format);
        map.insert(QStringLiteral("capacityGiB"), volume.capacityGiB);
        map.insert(QStringLiteral("allocationGiB"), volume.allocationGiB);
        map.insert(QStringLiteral("path"), volume.path);
        map.insert(QStringLiteral("usedBy"), volume.usedBy);
        map.insert(QStringLiteral("referenced"), !volume.usedBy.isEmpty());
        list.append(map);
    }
    return list;
}

const libvirtdata::PoolDetail *StorageController::findPool(const QString &name) const
{
    if (name.isEmpty())
        return nullptr;
    for (const libvirtdata::PoolDetail &pool : m_pools) {
        if (pool.name == name)
            return &pool;
    }
    return nullptr;
}

void StorageController::setStatus(const QString &message)
{
    if (m_statusMessage == message)
        return;
    m_statusMessage = message;
    emit statusMessageChanged();
}

QString StorageController::reject(const QString &message)
{
    setStatus(message);
    emit actionRejected(message);
    return message;
}

void StorageController::refreshDefaultPool()
{
    QStringList names;
    for (const libvirtdata::PoolDetail &pool : m_pools)
        names << pool.name;
    const QString configured = m_config ? m_config->poolDefault() : QString();
    QString resolved = settingslogic::resolveDefaultPool(configured, names);
    // 用户本次会话内显式设置过的默认池优先（DConfig 不可用时也能生效）。
    if (!m_defaultOverride.isEmpty() && names.contains(m_defaultOverride))
        resolved = m_defaultOverride;
    if (m_defaultPool == resolved)
        return;
    m_defaultPool = resolved;
    emit defaultPoolChanged();
}

void StorageController::applyPools(const QVector<libvirtdata::PoolDetail> &pools)
{
    m_pools = pools;
    m_loaded = true;
    QStringList names;
    for (const libvirtdata::PoolDetail &pool : m_pools)
        names << pool.name;

    if (!m_selectedName.isEmpty() && !names.contains(m_selectedName))
        m_selectedName.clear();
    if (m_selectedName.isEmpty() && !names.isEmpty())
        m_selectedName = names.first();

    refreshDefaultPool();
    emit poolsChanged();
    emit selectedChanged();
}

void StorageController::refresh()
{
    setStatus(QStringLiteral("正在读取存储池…"));
    if (m_libvirt)
        m_libvirt->requestPools();
}

void StorageController::select(const QString &name)
{
    if (m_selectedName == name)
        return;
    if (!name.isEmpty() && !findPool(name))
        return;
    m_selectedName = name;
    emit selectedChanged();
}

void StorageController::toggleFavorite(const QString &name)
{
    if (!findPool(name)) {
        reject(QStringLiteral("存储池不存在：%1").arg(name));
        return;
    }
    m_favorites = readFavorites();
    const bool wasFavorite = m_favorites.contains(name);
    if (wasFavorite)
        m_favorites.removeAll(name);
    else
        m_favorites.append(name);
    writeFavorites(m_favorites);
    emit favoritesChanged();
    emit poolsChanged();
    emit selectedChanged();
    setStatus(wasFavorite ? QStringLiteral("已取消收藏：%1").arg(name)
                          : QStringLiteral("已收藏：%1").arg(name));
}

QString StorageController::createPool(const QString &name, const QString &path)
{
    const QString trimmedName = name.trimmed();
    const QString trimmedPath = path.trimmed();
    QStringList names;
    QStringList paths;
    for (const libvirtdata::PoolDetail &pool : m_pools) {
        names << pool.name;
        paths << pool.path;
    }
    const QString nameProblem = poolpolicy::nameError(trimmedName, names);
    if (!nameProblem.isEmpty())
        return reject(nameProblem);
    const QString pathProblem = poolpolicy::pathError(trimmedPath, paths);
    if (!pathProblem.isEmpty())
        return reject(pathProblem);

    m_pendingOp = QStringLiteral("createPool");
    setStatus(QStringLiteral("正在创建存储池：%1").arg(trimmedName));
    if (m_libvirt)
        m_libvirt->createPool(trimmedName, trimmedPath);
    emit actionDispatched(QStringLiteral("createPool"),
                          QVariantList{trimmedName, trimmedPath});
    return QString();
}

QString StorageController::deleteBlocker(const QString &name) const
{
    const libvirtdata::PoolDetail *pool = findPool(name);
    if (!pool)
        return QStringLiteral("存储池不存在：%1").arg(name);
    return poolpolicy::deleteBlocker(*pool);
}

QString StorageController::deleteConfirmText(const QString &name) const
{
    return QStringLiteral("确定删除存储池「%1」？\n仅移除池定义及其开机自启配置，不删除目录中的文件。").arg(name);
}

QString StorageController::deletePool(const QString &name)
{
    const libvirtdata::PoolDetail *pool = findPool(name);
    if (!pool)
        return reject(QStringLiteral("存储池不存在：%1").arg(name));
    const QString blocker = poolpolicy::deleteBlocker(*pool);
    if (!blocker.isEmpty())
        return reject(blocker);

    m_pendingOp = QStringLiteral("deletePool");
    setStatus(QStringLiteral("正在删除存储池：%1").arg(name));
    if (m_libvirt)
        m_libvirt->deletePool(name, false);
    emit actionDispatched(QStringLiteral("deletePool"), QVariantList{name});
    return QString();
}

QString StorageController::setDefaultPool(const QString &name)
{
    if (!findPool(name))
        return reject(QStringLiteral("存储池不存在：%1").arg(name));
    m_defaultOverride = name;
    if (m_config)
        m_config->setPoolDefault(name);
    if (m_defaultPool != name) {
        m_defaultPool = name;
        emit defaultPoolChanged();
    }
    emit poolsChanged();
    emit selectedChanged();
    setStatus(QStringLiteral("已将「%1」设为默认池").arg(name));
    emit actionDispatched(QStringLiteral("setDefaultPool"), QVariantList{name});
    return QString();
}

QString StorageController::ensurePoolReady(const QString &name)
{
    const libvirtdata::PoolDetail *pool = findPool(name);
    if (!pool)
        return reject(QStringLiteral("存储池不存在：%1").arg(name));
    if (pool->active && pool->autostart) {
        setStatus(QStringLiteral("存储池「%1」已处于活动状态并已设为开机自启").arg(name));
        return QString();
    }
    m_pendingOp = QStringLiteral("ensurePoolReady");
    setStatus(pool->active ? QStringLiteral("正在将存储池设为开机自启：%1").arg(name)
                           : QStringLiteral("正在启动存储池并设为开机自启：%1").arg(name));
    if (m_libvirt)
        m_libvirt->ensurePoolRunningAutostart(name);
    emit actionDispatched(QStringLiteral("ensurePoolReady"), QVariantList{name});
    return QString();
}

QString StorageController::poolNameError(const QString &name) const
{
    QStringList names;
    for (const libvirtdata::PoolDetail &pool : m_pools)
        names << pool.name;
    return poolpolicy::nameError(name, names);
}

QString StorageController::poolPathError(const QString &path) const
{
    QStringList paths;
    for (const libvirtdata::PoolDetail &pool : m_pools)
        paths << pool.path;
    const QString trimmed = path.trimmed();
    const QString cleaned = trimmed.isEmpty() ? QString() : QDir::cleanPath(trimmed);
    return poolpolicy::pathError(cleaned, paths);
}

QVariantMap StorageController::directoryInfo(const QString &rawPath) const
{
    QVariantMap info;
    const QString trimmed = rawPath.trimmed();
    const bool absolute = QDir::isAbsolutePath(trimmed);
    const QString normalized = trimmed.isEmpty() ? QString() : QDir::cleanPath(trimmed);
    const QFileInfo fi(normalized);
    const bool exists = absolute && !normalized.isEmpty() && fi.exists() && fi.isDir();

    QString name;
    if (normalized == QLatin1String("/"))
        name = QStringLiteral("/");
    else if (!normalized.isEmpty())
        name = fi.fileName();

    bool writable = false;
    bool readable = false;
    QString freeText;
    if (exists) {
        const QByteArray native = QFile::encodeName(normalized);
        writable = ::access(native.constData(), W_OK | X_OK) == 0;
        readable = ::access(native.constData(), R_OK | X_OK) == 0;
        const QStorageInfo storage(normalized);
        if (storage.isValid() && storage.isReady() && storage.bytesAvailable() >= 0)
            freeText = formatFreeSpace(storage.bytesAvailable());
    } else if (absolute && !normalized.isEmpty()) {
        // 目录尚未创建：沿父目录查找可写性与可用空间，用于提示“创建时自动新建”。
        QString probe = normalized;
        while (!probe.isEmpty() && probe != QLatin1String("/")) {
            const int slash = probe.lastIndexOf(QLatin1Char('/'));
            probe = slash <= 0 ? QStringLiteral("/") : probe.left(slash);
            const QFileInfo pfi(probe);
            if (pfi.exists() && pfi.isDir())
                break;
        }
        if (QFileInfo(probe).isDir()) {
            writable = ::access(QFile::encodeName(probe).constData(), W_OK | X_OK) == 0;
            const QStorageInfo storage(probe);
            if (storage.isValid() && storage.isReady() && storage.bytesAvailable() >= 0)
                freeText = formatFreeSpace(storage.bytesAvailable());
        }
    }

    info.insert(QStringLiteral("path"), normalized);
    info.insert(QStringLiteral("name"), name);
    info.insert(QStringLiteral("absolute"), absolute);
    info.insert(QStringLiteral("exists"), exists);
    info.insert(QStringLiteral("isDir"), exists);
    info.insert(QStringLiteral("writable"), writable);
    info.insert(QStringLiteral("readable"), readable);
    info.insert(QStringLiteral("freeText"), freeText);
    return info;
}

QString StorageController::homeDirectory() const
{
    return QDir::cleanPath(QDir::homePath());
}

void StorageController::onPoolsReady(QVector<libvirtdata::PoolDetail> pools)
{
    applyPools(pools);
}

void StorageController::onOperationFinished(bool ok, const QString &message)
{
    if (m_pendingOp.isEmpty())
        return; // 非本控制器发起的操作，避免覆盖存储池状态文案
    const QString op = m_pendingOp;
    m_pendingOp.clear();
    if (ok) {
        setStatus(message);
        // 仅刷新池列表，不用「正在读取存储池…」覆盖操作结果文案。
        if (m_libvirt)
            m_libvirt->requestPools();
    } else {
        const errorl10n::Result translated = errorl10n::translate(message);
        setStatus(translated.message);
        emit actionRejected(translated.message);
    }
    Q_UNUSED(op);
}

void StorageController::onReadFailed(const QString &target, const QString &message)
{
    if (target != QStringLiteral("存储池"))
        return;
    setStatus(QStringLiteral("%1读取失败：%2").arg(target, message));
    emit actionRejected(QStringLiteral("%1读取失败：%2").arg(target, message));
}
