#include "vmconfiglogic.h"

#include "base/domaincopy.h"

namespace vmconfiglogic {

namespace {

QString escapeXml(const QString &value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
    escaped.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
    escaped.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
    escaped.replace(QLatin1Char('"'), QStringLiteral("&quot;"));
    return escaped;
}

} // namespace

QStringList nicModels()
{
    return {QStringLiteral("virtio"), QStringLiteral("e1000e"), QStringLiteral("rtl8139")};
}

QStringList bootDevices()
{
    return {QStringLiteral("hd"), QStringLiteral("cdrom"), QStringLiteral("network"),
            QStringLiteral("fd")};
}

QString computeError(int vcpu, int memoryMiB, int hostCores, int hostMemoryMiB)
{
    if (hostCores > 0 && (vcpu < 1 || vcpu > hostCores)) {
        return QStringLiteral("CPU 核心数需在 1 到 %1 之间").arg(hostCores);
    }
    if (memoryMiB < 256)
        return QStringLiteral("内存不能小于 256 MiB");
    if (hostMemoryMiB > 0 && memoryMiB > hostMemoryMiB)
        return QStringLiteral("内存不能超过宿主物理内存（%1 MiB）").arg(hostMemoryMiB);
    return QString();
}

QString nicError(int existingCount, const QString &model, const QString &mac)
{
    if (existingCount >= 8)
        return QStringLiteral("单个虚拟机最多 8 块网卡");
    if (!nicModels().contains(model))
        return QStringLiteral("不支持的网卡型号：%1").arg(model);
    if (!mac.isEmpty() && !domaincopy::isValidMac(mac))
        return QStringLiteral("MAC 地址格式不正确：%1").arg(mac);
    return QString();
}

QString nicXml(const QString &model, const QString &mac, const QString &network,
               QString *error)
{
    if (network.trimmed().isEmpty()) {
        if (error)
            *error = QStringLiteral("网络不能为空");
        return QString();
    }
    if (!nicModels().contains(model)) {
        if (error)
            *error = QStringLiteral("不支持的网卡型号：%1").arg(model);
        return QString();
    }
    if (!mac.isEmpty() && !domaincopy::isValidMac(mac)) {
        if (error)
            *error = QStringLiteral("MAC 地址格式不正确：%1").arg(mac);
        return QString();
    }

    QString xml = QStringLiteral("<interface type='network'>");
    if (!mac.isEmpty())
        xml += QStringLiteral("<mac address='%1'/>").arg(escapeXml(mac));
    xml += QStringLiteral("<source network='%1'/>").arg(escapeXml(network.trimmed()));
    xml += QStringLiteral("<model type='%1'/>").arg(escapeXml(model));
    xml += QStringLiteral("</interface>");
    return xml;
}

QString bootOrderError(const QStringList &devices)
{
    if (devices.isEmpty())
        return QStringLiteral("引导顺序不能为空");
    const QStringList allowed = bootDevices();
    QStringList seen;
    for (const QString &device : devices) {
        if (!allowed.contains(device))
            return QStringLiteral("不支持的引导设备：%1").arg(device);
        if (seen.contains(device))
            return QStringLiteral("引导设备重复：%1").arg(device);
        seen << device;
    }
    return QString();
}

} // namespace vmconfiglogic
