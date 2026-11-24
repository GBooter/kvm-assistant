#include "domaincopy.h"

#include "base/xmlbuilder.h"

#include <QDomDocument>
#include <QUuid>

#include <cstdio>

namespace domaincopy {

namespace {

QString hexByte(int value)
{
    char buffer[8];
    std::snprintf(buffer, sizeof(buffer), "%02x", value & 0xff);
    return QString::fromLatin1(buffer);
}

void setElementText(QDomDocument &doc, QDomElement &element, const QString &text)
{
    if (element.firstChild().isText()) {
        element.firstChild().toText().setData(text);
        return;
    }
    while (!element.firstChild().isNull())
        element.removeChild(element.firstChild());
    element.appendChild(doc.createTextNode(text));
}

} // namespace

QString nameError(const QString &name, const QStringList &existingNames)
{
    const QString problem = xmlbuilder::nameError(name);
    if (!problem.isEmpty())
        return problem;
    if (existingNames.contains(name.trimmed()))
        return QStringLiteral("虚拟机名称已存在：%1").arg(name.trimmed());
    return QString();
}

QString newUuid()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QString macForSeed(quint32 seed, int index)
{
    // 52:54:00 是 QEMU 常用前缀；第 1 字节 0x52 的本地管理位已置位。
    const int b3 = int((seed >> 16) & 0xff);
    const int b4 = int(((seed >> 8) & 0xff) ^ ((index * 37) & 0xff));
    const int b5 = int((seed & 0xff) ^ ((index * 59 + 0x13) & 0xff));
    return QStringLiteral("52:54:00:%1:%2:%3").arg(hexByte(b3), hexByte(b4), hexByte(b5));
}

bool isValidMac(const QString &mac)
{
    const QStringList parts = mac.split(QLatin1Char(':'));
    if (parts.size() != 6)
        return false;
    for (const QString &part : parts) {
        if (part.size() != 2)
            return false;
        bool ok = false;
        part.toInt(&ok, 16);
        if (!ok)
            return false;
    }
    return true;
}

QString nvramPathFor(const QString &name)
{
    return QStringLiteral("/var/lib/libvirt/qemu/nvram/%1_VARS.fd").arg(name);
}

QString rewriteForClone(const QString &xml, const QString &newName, const QString &newUuid,
                        const QHash<QString, QString> &diskPathMap, quint32 macSeed,
                        QString *error)
{
    QDomDocument doc;
    if (!doc.setContent(xml)) {
        if (error)
            *error = QStringLiteral("解析虚拟机 XML 失败");
        return QString();
    }

    QDomElement domain = doc.documentElement();
    if (domain.tagName() != QLatin1String("domain")) {
        if (error)
            *error = QStringLiteral("XML 根元素不是 domain");
        return QString();
    }

    QDomElement nameElement = domain.firstChildElement(QStringLiteral("name"));
    if (nameElement.isNull()) {
        nameElement = doc.createElement(QStringLiteral("name"));
        domain.insertBefore(nameElement, domain.firstChild());
    }
    setElementText(doc, nameElement, newName);

    QDomElement uuidElement = domain.firstChildElement(QStringLiteral("uuid"));
    if (uuidElement.isNull()) {
        uuidElement = doc.createElement(QStringLiteral("uuid"));
        domain.insertAfter(uuidElement, nameElement);
    }
    setElementText(doc, uuidElement, newUuid);

    if (QDomElement nvram = domain.firstChildElement(QStringLiteral("os"))
                                .firstChildElement(QStringLiteral("nvram"));
        !nvram.isNull()) {
        setElementText(doc, nvram, nvramPathFor(newName));
    }

    const QDomNodeList disks = doc.elementsByTagName(QStringLiteral("disk"));
    for (int i = 0; i < disks.size(); ++i) {
        const QDomElement disk = disks.at(i).toElement();
        if (disk.attribute(QStringLiteral("device")) != QLatin1String("disk"))
            continue;
        if (disk.attribute(QStringLiteral("type")) != QLatin1String("file"))
            continue;
        QDomElement source = disk.firstChildElement(QStringLiteral("source"));
        if (source.isNull())
            continue;
        const QString oldPath = source.attribute(QStringLiteral("file"));
        if (!diskPathMap.contains(oldPath)) {
            if (error)
                *error = QStringLiteral("磁盘路径缺少克隆映射：%1").arg(oldPath);
            return QString();
        }
        source.setAttribute(QStringLiteral("file"), diskPathMap.value(oldPath));
    }

    const QDomNodeList interfaces = doc.elementsByTagName(QStringLiteral("interface"));
    for (int i = 0; i < interfaces.size(); ++i) {
        QDomElement interface = interfaces.at(i).toElement();
        QDomElement mac = interface.firstChildElement(QStringLiteral("mac"));
        if (mac.isNull()) {
            mac = doc.createElement(QStringLiteral("mac"));
            interface.insertBefore(mac, interface.firstChild());
        }
        mac.setAttribute(QStringLiteral("address"), macForSeed(macSeed, i));
    }

    return doc.toString(4);
}

QString rewriteDiskPaths(const QString &xml, const QHash<QString, QString> &diskPathMap,
                         QString *error)
{
    QDomDocument doc;
    if (!doc.setContent(xml)) {
        if (error)
            *error = QStringLiteral("解析虚拟机 XML 失败");
        return QString();
    }

    const QDomNodeList disks = doc.elementsByTagName(QStringLiteral("disk"));
    for (int i = 0; i < disks.size(); ++i) {
        const QDomElement disk = disks.at(i).toElement();
        if (disk.attribute(QStringLiteral("device")) != QLatin1String("disk"))
            continue;
        if (disk.attribute(QStringLiteral("type")) != QLatin1String("file"))
            continue;
        QDomElement source = disk.firstChildElement(QStringLiteral("source"));
        if (source.isNull())
            continue;
        const QString oldPath = source.attribute(QStringLiteral("file"));
        if (!diskPathMap.contains(oldPath)) {
            if (error)
                *error = QStringLiteral("磁盘路径缺少迁移映射：%1").arg(oldPath);
            return QString();
        }
        source.setAttribute(QStringLiteral("file"), diskPathMap.value(oldPath));
    }

    return doc.toString(4);
}

QString rewriteSnapshotForClone(const QString &snapshotXml, const QString &newDomainName,
                                const QString &newUuid,
                                const QHash<QString, QString> &diskPathMap, QString *error)
{
    QDomDocument doc;
    if (!doc.setContent(snapshotXml)) {
        if (error)
            *error = QStringLiteral("解析快照 XML 失败");
        return QString();
    }

    QDomElement root = doc.documentElement();
    QDomElement domain = root.firstChildElement(QStringLiteral("domain"));
    if (!domain.isNull()) {
        QDomElement name = domain.firstChildElement(QStringLiteral("name"));
        if (!name.isNull())
            setElementText(doc, name, newDomainName);
        QDomElement uuid = domain.firstChildElement(QStringLiteral("uuid"));
        if (!uuid.isNull())
            setElementText(doc, uuid, newUuid);
    }

    // 快照内的磁盘路径（含 <domain>/<devices> 与 <disks>）按映射替换。
    const QDomNodeList disks = doc.elementsByTagName(QStringLiteral("disk"));
    for (int i = 0; i < disks.size(); ++i) {
        const QDomElement disk = disks.at(i).toElement();
        if (disk.attribute(QStringLiteral("type")) != QLatin1String("file"))
            continue;
        QDomElement source = disk.firstChildElement(QStringLiteral("source"));
        if (source.isNull())
            continue;
        const QString oldPath = source.attribute(QStringLiteral("file"));
        if (diskPathMap.contains(oldPath))
            source.setAttribute(QStringLiteral("file"), diskPathMap.value(oldPath));
    }

    return doc.toString(4);
}

qint64 requiredGiB(const QVector<libvirtdata::DiskInfo> &disks)
{
    qint64 total = 0;
    for (const libvirtdata::DiskInfo &disk : disks) {
        if (disk.device != QLatin1String("disk"))
            continue;
        total += qMax<qint64>(1, disk.allocationGiB);
    }
    return total;
}

QString spaceError(qint64 availableGiB, qint64 required)
{
    if (required <= 0)
        return QStringLiteral("没有可迁移的磁盘");
    if (availableGiB < required) {
        return QStringLiteral("目标池空间不足：需要约 %1 GiB，可用 %2 GiB")
            .arg(required)
            .arg(availableGiB);
    }
    return QString();
}

} // namespace domaincopy
