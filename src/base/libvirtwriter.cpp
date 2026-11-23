#include "libvirtwriter.h"

#include "base/libvirtreader.h"
#include "base/snapshotlogic.h"
#include "base/xmlbuilder.h"

#include <libvirt/libvirt.h>
#include <libvirt/virterror.h>

#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QTextStream>

#include <cstdlib>
#include <unistd.h>

namespace libvirtwrite {

namespace {

struct ConnectionGuard {
    virConnectPtr conn = nullptr;
    ~ConnectionGuard()
    {
        if (conn)
            virConnectClose(conn);
    }
};

struct DomainGuard {
    virDomainPtr domain = nullptr;
    ~DomainGuard()
    {
        if (domain)
            virDomainFree(domain);
    }
};

struct PoolGuard {
    virStoragePoolPtr pool = nullptr;
    ~PoolGuard()
    {
        if (pool)
            virStoragePoolFree(pool);
    }
};

struct VolGuard {
    virStorageVolPtr vol = nullptr;
    ~VolGuard()
    {
        if (vol)
            virStorageVolFree(vol);
    }
};

QString escapeXml(const QString &value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
    escaped.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
    escaped.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
    escaped.replace(QLatin1Char('"'), QStringLiteral("&quot;"));
    return escaped;
}

bool openRw(ConnectionGuard &guard, QString *error)
{
    virResetLastError();
    guard.conn = virConnectOpen(RW_URI);
    if (!guard.conn) {
        if (error)
            *error = libvirtdata::lastErrorText();
        return false;
    }
    return true;
}

virDomainPtr lookup(virConnectPtr conn, const QString &name, QString *error)
{
    virResetLastError();
    virDomainPtr domain = virDomainLookupByName(conn, name.toUtf8().constData());
    if (!domain && error)
        *error = libvirtdata::lastErrorText();
    return domain;
}

virDomainSnapshotPtr lookupSnapshot(virDomainPtr domain, const QString &name, QString *error)
{
    virResetLastError();
    virDomainSnapshotPtr snapshot =
        virDomainSnapshotLookupByName(domain, name.toUtf8().constData(), 0);
    if (!snapshot && error)
        *error = QStringLiteral("快照不存在：%1").arg(name);
    return snapshot;
}

bool fail(QString *error, const QString &message)
{
    if (error)
        *error = message;
    return false;
}

bool callDomainAction(const QString &name, QString *error,
                      const char *operation,
                      int (*action)(virDomainPtr))
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, name, error)};
    if (!domain.domain)
        return false;
    virResetLastError();
    if (action(domain.domain) < 0)
        return fail(error, QStringLiteral("%1失败：%2").arg(QString::fromUtf8(operation),
                                                             libvirtdata::lastErrorText()));
    return true;
}

QString domainXml(virDomainPtr domain, unsigned int flags)
{
    char *xml = virDomainGetXMLDesc(domain, flags);
    if (!xml)
        return QString();
    const QString result = QString::fromUtf8(xml);
    free(xml);
    return result;
}

virStoragePoolPtr ensurePool(virConnectPtr conn, const CreatePlan &plan, QString *error)
{
    const QByteArray name = plan.poolName.toUtf8();
    virStoragePoolPtr pool = virStoragePoolLookupByName(conn, name.constData());
    if (pool) {
        if (virStoragePoolIsActive(pool) != 1 && virStoragePoolCreate(pool, 0) < 0) {
            *error = libvirtdata::lastErrorText();
            virStoragePoolFree(pool);
            return nullptr;
        }
        virStoragePoolRefresh(pool, 0);
        return pool;
    }

    if (plan.newPoolPath.isEmpty()) {
        *error = QStringLiteral("存储池不存在：%1").arg(plan.poolName);
        return nullptr;
    }
    if (!QDir::isAbsolutePath(plan.newPoolPath)) {
        *error = QStringLiteral("存储位置必须是绝对路径");
        return nullptr;
    }

    QDir().mkpath(plan.newPoolPath);
    QFile::setPermissions(plan.newPoolPath,
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner
                              | QFileDevice::ExeOwner | QFileDevice::ReadGroup
                              | QFileDevice::ExeGroup | QFileDevice::ReadOther
                              | QFileDevice::ExeOther);

    const QString xml = QStringLiteral(
        "<pool type='dir'><name>%1</name><target><path>%2</path></target>"
        "<permissions><mode>0755</mode><owner>%3</owner><group>%4</group></permissions></pool>")
        .arg(escapeXml(plan.poolName), escapeXml(plan.newPoolPath))
        .arg(getuid())
        .arg(getgid());
    pool = virStoragePoolDefineXML(conn, xml.toUtf8().constData(), 0);
    if (!pool) {
        *error = libvirtdata::lastErrorText();
        return nullptr;
    }
    virStoragePoolBuild(pool, 0);   // 目录已存在时可能报错，继续 Create
    if (virStoragePoolCreate(pool, 0) < 0) {
        *error = libvirtdata::lastErrorText();
        virStoragePoolFree(pool);
        return nullptr;
    }
    virStoragePoolSetAutostart(pool, 0);
    virStoragePoolRefresh(pool, 0);
    return pool;
}

virStorageVolPtr createVolume(virStoragePoolPtr pool, const QString &name,
                              qint64 capacity, const char *unit,
                              const char *format, QString *error)
{
    virStorageVolPtr existing = virStorageVolLookupByName(pool, name.toUtf8().constData());
    if (existing) {
        virStorageVolFree(existing);
        *error = QStringLiteral("卷已存在：%1").arg(name);
        return nullptr;
    }

    const QString xml = QStringLiteral(
        "<volume><name>%1</name><capacity unit='%2'>%3</capacity>"
        "<target><format type='%4'/></target>"
        "<permissions><mode>0660</mode><owner>64055</owner><group>64055</group></permissions>"
        "</volume>")
        .arg(escapeXml(name), QString::fromLatin1(unit))
        .arg(capacity)
        .arg(QString::fromLatin1(format));
    virStorageVolPtr volume = virStorageVolCreateXML(pool, xml.toUtf8().constData(), 0);
    if (!volume)
        *error = libvirtdata::lastErrorText();
    return volume;
}

bool uploadIso(virConnectPtr conn, virStorageVolPtr volume, const QString &path,
               qint64 totalBytes, const ProgressCallback &progress, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("无法读取 ISO：%1").arg(path);
        return false;
    }
    if (totalBytes <= 0) {
        *error = QStringLiteral("ISO 文件为空：%1").arg(path);
        return false;
    }

    virStreamPtr stream = virStreamNew(conn, 0);
    if (!stream) {
        *error = libvirtdata::lastErrorText();
        return false;
    }
    if (virStorageVolUpload(volume, stream, 0, totalBytes, 0) < 0) {
        *error = libvirtdata::lastErrorText();
        virStreamFree(stream);
        return false;
    }

    qint64 done = 0;
    int lastPercent = -1;
    while (!file.atEnd()) {
        const QByteArray chunk = file.read(4 * 1024 * 1024);
        if (chunk.isEmpty())
            break;
        if (virStreamSend(stream, chunk.constData(), size_t(chunk.size())) < 0) {
            *error = libvirtdata::lastErrorText();
            virStreamAbort(stream);
            virStreamFree(stream);
            return false;
        }
        done += chunk.size();
        const int percent = 20 + int(60 * done / totalBytes);
        if (percent != lastPercent) {
            lastPercent = percent;
            if (progress)
                progress(qMin(percent, 80), QStringLiteral("正在导入安装镜像…"));
        }
    }
    if (virStreamFinish(stream) < 0) {
        *error = libvirtdata::lastErrorText();
        virStreamFree(stream);
        return false;
    }
    virStreamFree(stream);
    return true;
}

} // namespace

QVector<uint> keyCodesFor(const QString &combo, QString *error)
{
    // Linux input-event-codes（keycodes，不是 X11 keycode）
    static const QHash<QString, uint> codes{
        {QStringLiteral("ctrl"), 29},      // KEY_LEFTCTRL
        {QStringLiteral("control"), 29},
        {QStringLiteral("alt"), 56},       // KEY_LEFTALT
        {QStringLiteral("shift"), 42},     // KEY_LEFTSHIFT
        {QStringLiteral("del"), 111},      // KEY_DELETE
        {QStringLiteral("delete"), 111},
        {QStringLiteral("esc"), 1},        // KEY_ESC
        {QStringLiteral("escape"), 1},
        {QStringLiteral("tab"), 15},       // KEY_TAB
        {QStringLiteral("enter"), 28},     // KEY_ENTER
        {QStringLiteral("return"), 28},
    };

    QVector<uint> result;
    const QStringList parts = combo.split(QLatin1Char('+'), Qt::SkipEmptyParts);
    if (parts.isEmpty()) {
        if (error)
            *error = QStringLiteral("按键组合不能为空");
        return result;
    }
    for (const QString &part : parts) {
        const QString key = part.trimmed().toLower();
        auto it = codes.constFind(key);
        if (it == codes.constEnd()) {
            if (error)
                *error = QStringLiteral("不支持的按键：%1").arg(part.trimmed());
            return QVector<uint>();
        }
        result << it.value();
    }
    return result;
}

bool isUefiXml(const QString &xml)
{
    return xml.contains(QStringLiteral("type=\"pflash\""))
           || xml.contains(QStringLiteral("type='pflash'"))
           || xml.contains(QStringLiteral("firmware=\"efi\""))
           || xml.contains(QStringLiteral("firmware='efi'"));
}

QStringList diskPathsFromXml(const QString &xml)
{
    QStringList paths;
    QDomDocument doc;
    if (!doc.setContent(xml))
        return paths;

    const QDomNodeList disks = doc.elementsByTagName(QStringLiteral("disk"));
    for (int i = 0; i < disks.size(); ++i) {
        const QDomElement disk = disks.at(i).toElement();
        if (disk.attribute(QStringLiteral("device")) != QLatin1String("disk"))
            continue;
        if (disk.attribute(QStringLiteral("type")) != QLatin1String("file"))
            continue;
        const QDomElement source = disk.firstChildElement(QStringLiteral("source"));
        if (source.isNull())
            continue;
        const QString file = source.attribute(QStringLiteral("file"));
        if (!file.isEmpty())
            paths << file;
    }
    return paths;
}

bool canRename(bool uefi, bool active, QString *reason)
{
    if (active) {
        if (reason)
            *reason = QStringLiteral("请先关机再重命名");
        return false;
    }
    if (uefi) {
        // T-21/D5：nvram 同步性未实测前，一期禁用 UEFI 重命名。
        if (reason)
            *reason = QStringLiteral("UEFI 虚拟机重命名待 nvram 同步实测，暂不支持");
        return false;
    }
    return true;
}

bool startDomain(const QString &name, QString *error)
{
    return callDomainAction(name, error, "启动", [](virDomainPtr d) {
        return virDomainCreate(d);
    });
}

bool shutdownDomain(const QString &name, QString *error)
{
    return callDomainAction(name, error, "关机", [](virDomainPtr d) {
        return virDomainShutdown(d);
    });
}

bool forceOffDomain(const QString &name, QString *error)
{
    return callDomainAction(name, error, "强制断电", [](virDomainPtr d) {
        return virDomainDestroy(d);
    });
}

bool pauseDomain(const QString &name, QString *error)
{
    return callDomainAction(name, error, "暂停", [](virDomainPtr d) {
        return virDomainSuspend(d);
    });
}

bool resumeDomain(const QString &name, QString *error)
{
    return callDomainAction(name, error, "恢复运行", [](virDomainPtr d) {
        return virDomainResume(d);
    });
}

bool rebootDomain(const QString &name, QString *error)
{
    return callDomainAction(name, error, "重启", [](virDomainPtr d) {
        return virDomainReboot(d, 0);
    });
}

bool saveState(const QString &name, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, name, error)};
    if (!domain.domain)
        return false;
    if (virDomainIsActive(domain.domain) != 1)
        return fail(error, QStringLiteral("只有运行中的虚拟机可以保存状态"));
    virResetLastError();
    if (virDomainManagedSave(domain.domain, 0) < 0)
        return fail(error, QStringLiteral("保存状态失败：%1").arg(libvirtdata::lastErrorText()));
    return true;
}

bool restoreState(const QString &name, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, name, error)};
    if (!domain.domain)
        return false;
    if (virDomainIsActive(domain.domain) == 1)
        return fail(error, QStringLiteral("虚拟机已在运行"));
    if (virDomainHasManagedSaveImage(domain.domain, 0) != 1)
        return fail(error, QStringLiteral("没有可恢复的保存状态"));
    virResetLastError();
    if (virDomainCreate(domain.domain) < 0)
        return fail(error, QStringLiteral("恢复状态失败：%1").arg(libvirtdata::lastErrorText()));
    return true;
}

bool discardSavedState(const QString &name, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, name, error)};
    if (!domain.domain)
        return false;
    if (virDomainIsActive(domain.domain) == 1)
        return fail(error, QStringLiteral("请先关机再放弃保存状态"));
    if (virDomainHasManagedSaveImage(domain.domain, 0) != 1)
        return fail(error, QStringLiteral("没有可放弃的保存状态"));
    virResetLastError();
    if (virDomainManagedSaveRemove(domain.domain, 0) < 0)
        return fail(error, QStringLiteral("放弃保存状态失败：%1").arg(libvirtdata::lastErrorText()));
    return true;
}

bool hasManagedSave(const QString &name, bool *has, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, name, error)};
    if (!domain.domain)
        return false;
    const int result = virDomainHasManagedSaveImage(domain.domain, 0);
    if (result < 0)
        return fail(error, libvirtdata::lastErrorText());
    if (has)
        *has = result == 1;
    return true;
}

bool renameDomain(const QString &oldName, const QString &newName, QString *error)
{
    const QString nameProblem = xmlbuilder::nameError(newName);
    if (!nameProblem.isEmpty())
        return fail(error, nameProblem);

    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    virDomainPtr domain = lookup(conn.conn, oldName, error);
    if (!domain)
        return false;

    virDomainInfo info;
    if (virDomainGetInfo(domain, &info) < 0) {
        const QString message = libvirtdata::lastErrorText();
        virDomainFree(domain);
        return fail(error, message);
    }

    const QString xml = domainXml(domain, VIR_DOMAIN_XML_INACTIVE);
    QString reason;
    if (!canRename(isUefiXml(xml), info.state != VIR_DOMAIN_SHUTOFF, &reason)) {
        virDomainFree(domain);
        return fail(error, reason);
    }

    virResetLastError();
    // 本机 libvirt 9.10 的 virDomainRename 返回 int（0 成功），不返回新对象。
    if (virDomainRename(domain, newName.toUtf8().constData(), 0) < 0) {
        const QString message = libvirtdata::lastErrorText();
        virDomainFree(domain);
        return fail(error, message);
    }
    virDomainFree(domain);
    return true;
}

bool setNote(const QString &name, const QString &note, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, name, error)};
    if (!domain.domain)
        return false;

    const QByteArray utf8 = note.toUtf8();
    virResetLastError();
    if (virDomainSetMetadata(domain.domain, VIR_DOMAIN_METADATA_DESCRIPTION,
                             note.isEmpty() ? nullptr : utf8.constData(),
                             nullptr, nullptr, 0) < 0) {
        return fail(error, QStringLiteral("保存备注失败：%1").arg(libvirtdata::lastErrorText()));
    }
    return true;
}

bool removeDomain(const QString &name, bool removeDisks, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, name, error)};
    if (!domain.domain)
        return false;

    if (virDomainIsActive(domain.domain) == 1)
        return fail(error, QStringLiteral("请先关机再删除"));

    // 先删全部快照（含子快照），否则 undefine 会被拒绝。
    virDomainSnapshotPtr *snapshots = nullptr;
    const int snapshotCount = virDomainListAllSnapshots(domain.domain, &snapshots, 0);
    if (snapshotCount < 0)
        return fail(error, QStringLiteral("读取快照失败：%1").arg(libvirtdata::lastErrorText()));
    for (int i = 0; i < snapshotCount; ++i) {
        if (!snapshots[i])
            continue;
        virResetLastError();
        const int rc = virDomainSnapshotDelete(snapshots[i], VIR_DOMAIN_SNAPSHOT_DELETE_CHILDREN);
        virDomainSnapshotFree(snapshots[i]);
        if (rc < 0) {
            free(snapshots);
            return fail(error, QStringLiteral("删除快照失败：%1").arg(libvirtdata::lastErrorText()));
        }
    }
    free(snapshots);

    const QString xml = domainXml(domain.domain, VIR_DOMAIN_XML_INACTIVE);
    const QStringList diskPaths = diskPathsFromXml(xml);

    unsigned int flags = 0;
    if (isUefiXml(xml))
        flags |= VIR_DOMAIN_UNDEFINE_NVRAM;
    if (virDomainHasManagedSaveImage(domain.domain, 0) == 1)
        flags |= VIR_DOMAIN_UNDEFINE_MANAGED_SAVE;

    virResetLastError();
    if (virDomainUndefineFlags(domain.domain, flags) < 0)
        return fail(error, QStringLiteral("删除虚拟机失败：%1").arg(libvirtdata::lastErrorText()));

    if (!removeDisks)
        return true;

    // 只删 libvirt 能识别的卷；不直接删任意文件路径，避免误删用户文件。
    QStringList failures;
    for (const QString &path : diskPaths) {
        virResetLastError();
        virStorageVolPtr volume = virStorageVolLookupByPath(conn.conn, path.toUtf8().constData());
        if (!volume) {
            virResetLastError();
            continue;
        }
        const int rc = virStorageVolDelete(volume, 0);
        const QString detail = rc < 0 ? libvirtdata::lastErrorText() : QString();
        virStorageVolFree(volume);
        if (rc < 0)
            failures << QStringLiteral("%1（%2）").arg(path, detail);
    }
    if (!failures.isEmpty())
        return fail(error, QStringLiteral("虚拟机已删除，但磁盘删除失败：%1").arg(failures.join(QStringLiteral("；"))));
    return true;
}

bool sendKey(const QString &name, const QString &combo, QString *error)
{
    QString keyError;
    const QVector<uint> keyCodes = keyCodesFor(combo, &keyError);
    if (keyCodes.isEmpty())
        return fail(error, keyError);

    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, name, error)};
    if (!domain.domain)
        return false;

    virResetLastError();
    QVector<uint> codes = keyCodes;   // virDomainSendKey 需要非 const 指针
    if (virDomainSendKey(domain.domain, 0, 1000, codes.data(),
                         int(codes.size()), 0) < 0) {
        return fail(error, QStringLiteral("发送按键失败：%1").arg(libvirtdata::lastErrorText()));
    }
    return true;
}

bool changeMedia(const QString &name, const QString &isoPath, QString *error)
{
    if (!QFileInfo(isoPath).isFile())
        return fail(error, QStringLiteral("ISO 文件不存在：%1").arg(isoPath));
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, name, error)};
    if (!domain.domain)
        return false;

    const bool active = virDomainIsActive(domain.domain) == 1;
    const QString xml = domainXml(domain.domain, active ? 0 : VIR_DOMAIN_XML_INACTIVE);
    QDomDocument doc;
    if (!doc.setContent(xml))
        return fail(error, QStringLiteral("读取虚拟机 XML 失败"));

    QDomElement cdrom;
    const QDomNodeList disks = doc.elementsByTagName(QStringLiteral("disk"));
    for (int i = 0; i < disks.size(); ++i) {
        const QDomElement disk = disks.at(i).toElement();
        if (disk.attribute(QStringLiteral("device")) == QLatin1String("cdrom")) {
            cdrom = disk;
            break;
        }
    }
    if (cdrom.isNull())
        return fail(error, QStringLiteral("该虚拟机没有光驱"));
    if (cdrom.attribute(QStringLiteral("type")) != QLatin1String("file"))
        return fail(error, QStringLiteral("仅支持 file 类型光驱换盘"));

    QDomElement source = cdrom.firstChildElement(QStringLiteral("source"));
    if (source.isNull()) {
        source = doc.createElement(QStringLiteral("source"));
        cdrom.appendChild(source);
    }
    source.setAttribute(QStringLiteral("file"), isoPath);

    // virDomainUpdateDeviceFlags 需要单个设备 XML，不是整个 domain XML。
    QString deviceXml;
    QTextStream stream(&deviceXml);
    cdrom.save(stream, 4);
    const QByteArray updated = deviceXml.toUtf8();
    const unsigned int flags = active
        ? (VIR_DOMAIN_DEVICE_MODIFY_LIVE | VIR_DOMAIN_DEVICE_MODIFY_CONFIG)
        : VIR_DOMAIN_DEVICE_MODIFY_CONFIG;

    virResetLastError();
    if (virDomainUpdateDeviceFlags(domain.domain, updated.constData(), flags) < 0) {
        return fail(error, QStringLiteral("换盘失败：%1").arg(libvirtdata::lastErrorText()));
    }
    return true;
}

bool createSnapshot(const QString &domainName, const QString &snapshotName,
                    const QString &description, bool includeMemory, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    const QByteArray xml =
        snapshotlogic::snapshotXml(snapshotName, description, includeMemory).toUtf8();
    virResetLastError();
    virDomainSnapshotPtr snapshot =
        virDomainSnapshotCreateXML(domain.domain, xml.constData(), 0);
    if (!snapshot) {
        return fail(error, QStringLiteral("创建快照失败：%1").arg(libvirtdata::lastErrorText()));
    }
    virDomainSnapshotFree(snapshot);
    return true;
}

bool revertSnapshot(const QString &domainName, const QString &snapshotName, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    virDomainSnapshotPtr snapshot = lookupSnapshot(domain.domain, snapshotName, error);
    if (!snapshot)
        return false;

    virResetLastError();
    const int rc = virDomainRevertToSnapshot(snapshot, 0);
    const QString detail = rc < 0 ? libvirtdata::lastErrorText() : QString();
    virDomainSnapshotFree(snapshot);
    if (rc < 0)
        return fail(error, QStringLiteral("回滚失败：%1").arg(detail));
    return true;
}

bool deleteSnapshot(const QString &domainName, const QString &snapshotName,
                    bool deleteChildren, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    virDomainSnapshotPtr snapshot = lookupSnapshot(domain.domain, snapshotName, error);
    if (!snapshot)
        return false;

    virResetLastError();
    const unsigned int flags =
        deleteChildren ? VIR_DOMAIN_SNAPSHOT_DELETE_CHILDREN : 0u;
    const int rc = virDomainSnapshotDelete(snapshot, flags);
    const QString detail = rc < 0 ? libvirtdata::lastErrorText() : QString();
    virDomainSnapshotFree(snapshot);
    if (rc < 0)
        return fail(error, QStringLiteral("删除快照失败：%1").arg(detail));
    return true;
}

bool defineDirectoryPool(const QString &poolName, const QString &path, QString *error)
{
    if (poolName.trimmed().isEmpty())
        return fail(error, QStringLiteral("存储池名称不能为空"));
    if (!QDir::isAbsolutePath(path))
        return fail(error, QStringLiteral("存储目录必须是绝对路径"));

    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;

    PoolGuard existing{virStoragePoolLookupByName(conn.conn, poolName.toUtf8().constData())};
    if (existing.pool)
        return fail(error, QStringLiteral("存储池已存在：%1").arg(poolName));
    virResetLastError();

    QDir().mkpath(path);
    if (!QFile::setPermissions(path,
                               QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                   | QFileDevice::ExeOwner | QFileDevice::ReadGroup
                                   | QFileDevice::ExeGroup | QFileDevice::ReadOther
                                   | QFileDevice::ExeOther)) {
        return fail(error, QStringLiteral("无法设置存储目录权限：%1").arg(path));
    }

    const QString xml = QStringLiteral(
        "<pool type='dir'><name>%1</name><target><path>%2</path></target>"
        "<permissions><mode>0755</mode><owner>%3</owner><group>%4</group></permissions></pool>")
        .arg(escapeXml(poolName), escapeXml(path))
        .arg(getuid())
        .arg(getgid());
    virStoragePoolPtr pool = virStoragePoolDefineXML(conn.conn, xml.toUtf8().constData(), 0);
    if (!pool)
        return fail(error, QStringLiteral("创建存储池失败：%1").arg(libvirtdata::lastErrorText()));

    virStoragePoolBuild(pool, 0);   // 目录已存在时会报错，继续 Create
    if (virStoragePoolCreate(pool, 0) < 0) {
        const QString detail = libvirtdata::lastErrorText();
        virStoragePoolUndefine(pool);
        virStoragePoolFree(pool);
        return fail(error, QStringLiteral("启动存储池失败：%1").arg(detail));
    }
    virStoragePoolSetAutostart(pool, 0);
    virStoragePoolRefresh(pool, 0);
    virStoragePoolFree(pool);
    return true;
}

bool deletePool(const QString &poolName, bool deleteVolumes, QString *error)
{
    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;

    PoolGuard pool{virStoragePoolLookupByName(conn.conn, poolName.toUtf8().constData())};
    if (!pool.pool) {
        virResetLastError();
        return fail(error, QStringLiteral("存储池不存在：%1").arg(poolName));
    }

    QStringList failures;
    if (deleteVolumes) {
        virStorageVolPtr *volumes = nullptr;
        const int count = virStoragePoolListAllVolumes(pool.pool, &volumes, 0);
        if (count < 0) {
            virResetLastError();
        } else {
            for (int i = 0; i < count; ++i) {
                if (!volumes[i])
                    continue;
                virResetLastError();
                if (virStorageVolDelete(volumes[i], 0) < 0)
                    failures << libvirtdata::lastErrorText();
                virStorageVolFree(volumes[i]);
            }
            free(volumes);
        }
    }

    if (virStoragePoolIsActive(pool.pool) == 1) {
        virResetLastError();
        if (virStoragePoolDestroy(pool.pool) < 0)
            failures << libvirtdata::lastErrorText();
    }

    virResetLastError();
    if (virStoragePoolUndefine(pool.pool) < 0)
        failures << libvirtdata::lastErrorText();

    if (!failures.isEmpty())
        return fail(error, QStringLiteral("删除存储池失败：%1")
                               .arg(failures.join(QStringLiteral("；"))));
    return true;
}

bool resizeDisk(const QString &domainName, const QString &diskTarget,
                qint64 newCapacityBytes, QString *error)
{
    if (newCapacityBytes <= 0)
        return fail(error, QStringLiteral("新容量必须大于 0"));

    ConnectionGuard conn;
    if (!openRw(conn, error))
        return false;
    DomainGuard domain{lookup(conn.conn, domainName, error)};
    if (!domain.domain)
        return false;

    const bool active = virDomainIsActive(domain.domain) == 1;
    const QString xml = domainXml(domain.domain, VIR_DOMAIN_XML_INACTIVE);
    QDomDocument doc;
    if (!doc.setContent(xml))
        return fail(error, QStringLiteral("读取虚拟机 XML 失败"));

    QString diskPath;
    const QDomNodeList disks = doc.elementsByTagName(QStringLiteral("disk"));
    for (int i = 0; i < disks.size(); ++i) {
        const QDomElement disk = disks.at(i).toElement();
        if (disk.attribute(QStringLiteral("device")) != QLatin1String("disk"))
            continue;
        const QDomElement target = disk.firstChildElement(QStringLiteral("target"));
        if (target.attribute(QStringLiteral("dev")) != diskTarget)
            continue;
        const QDomElement source = disk.firstChildElement(QStringLiteral("source"));
        diskPath = source.attribute(QStringLiteral("file"));
        break;
    }
    if (diskPath.isEmpty())
        return fail(error, QStringLiteral("未找到可扩容的本地磁盘：%1").arg(diskTarget));

    const int snapshotCount = virDomainSnapshotNum(domain.domain, 0);
    if (snapshotCount > 0) {
        return fail(error, QStringLiteral("该虚拟机含 %1 个内部快照，扩容前请先删除快照")
                               .arg(snapshotCount));
    }

    unsigned long long currentCapacity = 0;
    if (active) {
        virDomainBlockInfo info;
        if (virDomainGetBlockInfo(domain.domain, diskTarget.toUtf8().constData(), &info, 0) == 0)
            currentCapacity = info.capacity;
    } else {
        virStorageVolPtr volume =
            virStorageVolLookupByPath(conn.conn, diskPath.toUtf8().constData());
        if (volume) {
            virStorageVolInfo info;
            if (virStorageVolGetInfo(volume, &info) == 0)
                currentCapacity = info.capacity;
            virStorageVolFree(volume);
        } else {
            virResetLastError();
        }
    }
    if (currentCapacity > 0 && newCapacityBytes <= qint64(currentCapacity))
        return fail(error, QStringLiteral("新容量必须大于当前容量，不支持缩小"));

    virResetLastError();
    int rc = -1;
    if (active) {
        rc = virDomainBlockResize(domain.domain, diskTarget.toUtf8().constData(),
                                  static_cast<unsigned long long>(newCapacityBytes),
                                  VIR_DOMAIN_BLOCK_RESIZE_BYTES);
    } else {
        VolGuard volume{virStorageVolLookupByPath(conn.conn, diskPath.toUtf8().constData())};
        if (!volume.vol)
            return fail(error, QStringLiteral("未找到磁盘对应卷：%1").arg(diskPath));
        rc = virStorageVolResize(volume.vol,
                                 static_cast<unsigned long long>(newCapacityBytes), 0);
    }
    if (rc < 0)
        return fail(error, QStringLiteral("扩容失败：%1").arg(libvirtdata::lastErrorText()));
    return true;
}

CreateResult createDomain(const CreatePlan &plan, const ProgressCallback &progress)
{
    CreateResult result;
    const auto report = [&progress](int percent, const QString &message) {
        if (progress)
            progress(percent, message);
    };

    ConnectionGuard conn;
    if (!openRw(conn, &result.error))
        return result;

    report(5, QStringLiteral("正在准备存储位置…"));
    PoolGuard pool{ensurePool(conn.conn, plan, &result.error)};
    if (!pool.pool)
        return result;

    xmlbuilder::DomainSpec spec = plan.spec;
    spec.diskSizeGiB = plan.diskSizeGiB;

    if (spec.diskPath.isEmpty()) {
        report(10, QStringLiteral("正在创建磁盘…"));
        const QString volumeName = plan.volumeName.isEmpty()
            ? spec.name + QStringLiteral(".qcow2")
            : plan.volumeName;
        VolGuard disk{createVolume(pool.pool, volumeName, plan.diskSizeGiB,
                                   "GiB", "qcow2", &result.error)};
        if (!disk.vol)
            return result;
        char *path = virStorageVolGetPath(disk.vol);
        spec.diskPath = path ? QString::fromUtf8(path) : QString();
        result.volumePath = spec.diskPath;
        free(path);
    } else {
        result.volumePath = spec.diskPath;
    }

    if (plan.importIso) {
        if (spec.isoPath.isEmpty()) {
            result.error = QStringLiteral("需要导入 ISO，但未选择安装镜像");
            return result;
        }
        const QFileInfo isoInfo(spec.isoPath);
        if (!isoInfo.isFile() || isoInfo.size() <= 0) {
            result.error = QStringLiteral("ISO 文件不存在或为空：%1").arg(spec.isoPath);
            return result;
        }
        report(20, QStringLiteral("正在导入安装镜像…"));
        const QString isoName = spec.name + QStringLiteral("-install.iso");
        VolGuard iso{createVolume(pool.pool, isoName, isoInfo.size(), "bytes", "raw",
                                  &result.error)};
        if (!iso.vol)
            return result;
        if (!uploadIso(conn.conn, iso.vol, spec.isoPath, isoInfo.size(), progress,
                       &result.error)) {
            virStorageVolDelete(iso.vol, 0);
            return result;
        }
        char *path = virStorageVolGetPath(iso.vol);
        spec.isoPath = path ? QString::fromUtf8(path) : QString();
        result.importedIsoPath = spec.isoPath;
        free(path);
    }

    report(85, QStringLiteral("正在定义虚拟机…"));
    const xmlbuilder::BuildResult built = xmlbuilder::build(spec);
    if (!built.ok) {
        result.error = built.errors.join(QStringLiteral("；"));
        return result;
    }

    DomainGuard domain{virDomainDefineXML(conn.conn, built.xml.toUtf8().constData())};
    if (!domain.domain) {
        result.error = QStringLiteral("定义虚拟机失败：%1").arg(libvirtdata::lastErrorText());
        return result;
    }
    result.domainName = spec.name;

    if (plan.start) {
        report(95, QStringLiteral("正在启动虚拟机…"));
        if (virDomainCreate(domain.domain) < 0) {
            result.error = QStringLiteral("虚拟机已定义但启动失败：%1")
                               .arg(libvirtdata::lastErrorText());
            return result;
        }
    }

    report(100, QStringLiteral("创建完成"));
    result.ok = true;
    return result;
}

} // namespace libvirtwrite
