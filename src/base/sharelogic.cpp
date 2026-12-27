#include "sharelogic.h"

#include <QAbstractSocket>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

QString configFilePath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    return QDir(dir).filePath(QStringLiteral("shares.json"));
}

QJsonObject readConfig()
{
    QFile file(configFilePath());
    if (!file.open(QIODevice::ReadOnly))
        return QJsonObject();
    return QJsonDocument::fromJson(file.readAll()).object();
}

bool writeConfig(const QJsonObject &root)
{
    const QString path = configFilePath();
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    return file.commit();
}

QString folderField(const QString &domainName, const QString &field)
{
    if (domainName.isEmpty())
        return QString();
    return readConfig().value(domainName).toObject().value(field).toString();
}

bool setFolderField(const QString &domainName, const QString &field, const QString &path)
{
    if (domainName.isEmpty())
        return false;
    QJsonObject root = readConfig();
    QJsonObject entry = root.value(domainName).toObject();
    if (path.isEmpty())
        entry.remove(field);
    else
        entry.insert(field, path);
    if (entry.isEmpty())
        root.remove(domainName);
    else
        root.insert(domainName, entry);
    return writeConfig(root);
}

} // namespace

namespace sharelogic {

QString shareName(const QString &domainName)
{
    QString cleaned;
    cleaned.reserve(domainName.size());
    for (const QChar c : domainName) {
        const ushort u = c.unicode();
        const bool keep = (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z')
                          || (u >= '0' && u <= '9') || c == QLatin1Char('.')
                          || c == QLatin1Char('_') || c == QLatin1Char('-');
        cleaned.append(keep ? c : QLatin1Char('-'));
    }
    while (cleaned.startsWith(QLatin1Char('-')))
        cleaned.remove(0, 1);
    while (cleaned.endsWith(QLatin1Char('-')))
        cleaned.chop(1);
    if (cleaned.isEmpty())
        cleaned = QStringLiteral("share");
    QString name = QStringLiteral("kvm-assistant-%1").arg(cleaned);
    if (name.size() > 32)
        name.truncate(32);
    return name;
}

QString validateFolder(const QString &path, bool readOnly)
{
    if (path.trimmed().isEmpty())
        return QStringLiteral("请选择共享目录");
    if (!QFileInfo(path).isAbsolute())
        return QStringLiteral("共享目录必须是绝对路径");
    const QFileInfo info(path);
    if (!info.exists())
        return QStringLiteral("共享目录不存在");
    if (!info.isDir())
        return QStringLiteral("共享路径不是目录");
    if (!(info.permissions() & QFileDevice::ReadOther))
        return QStringLiteral("目录权限不足，客户机无法读取");
    if (!readOnly && !(info.permissions() & QFileDevice::WriteOther))
        return QStringLiteral("目录不可写，客户机无法写入");
    return QString();
}

QString hostShareAddress()
{
    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &iface : interfaces) {
        const auto flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) || (flags & QNetworkInterface::IsLoopBack))
            continue;
        if (!iface.name().startsWith(QStringLiteral("virbr")))
            continue;
        for (const QNetworkAddressEntry &entry : iface.addressEntries()) {
            const QHostAddress address = entry.ip();
            if (address.protocol() == QAbstractSocket::IPv4Protocol)
                return address.toString();
        }
    }
    return QString();
}

QString smbUrl(const QString &host, const QString &share)
{
    if (host.isEmpty() || share.isEmpty())
        return QString();
    return QStringLiteral("smb://%1/%2").arg(host, share);
}

QString windowsUncPath(const QString &host, const QString &share)
{
    if (host.isEmpty() || share.isEmpty())
        return QString();
    return QStringLiteral("\\\\%1\\%2").arg(host, share);
}

QStringList usershareAddArgs(const QString &shareName, const QString &path, bool readOnly)
{
    return {
        QStringLiteral("usershare"),
        QStringLiteral("add"),
        shareName,
        path,
        QStringLiteral("KVM Assistant share"),
        readOnly ? QStringLiteral("Everyone:R") : QStringLiteral("Everyone:F"),
        QStringLiteral("guest_ok=y"),
    };
}

QStringList usershareDeleteArgs(const QString &shareName)
{
    return {QStringLiteral("usershare"), QStringLiteral("delete"), shareName};
}

QString spiceFolder(const QString &domainName)
{
    return folderField(domainName, QStringLiteral("spice"));
}

bool setSpiceFolder(const QString &domainName, const QString &path)
{
    return setFolderField(domainName, QStringLiteral("spice"), path);
}

QString smbFolder(const QString &domainName)
{
    return folderField(domainName, QStringLiteral("smb"));
}

bool setSmbFolder(const QString &domainName, const QString &path)
{
    return setFolderField(domainName, QStringLiteral("smb"), path);
}

} // namespace sharelogic
