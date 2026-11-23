#include "libvirtwriter.h"

#include "base/libvirtreader.h"
#include "base/xmlbuilder.h"

#include <libvirt/libvirt.h>
#include <libvirt/virterror.h>

#include <QDomDocument>
#include <QFileInfo>
#include <QHash>
#include <QTextStream>

#include <cstdlib>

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

} // namespace libvirtwrite
