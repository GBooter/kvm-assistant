#include "vmconfiglogic.h"

#include "base/domaincopy.h"

#include <QCoreApplication>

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

QStringList videoModels()
{
    return {QStringLiteral("qxl"), QStringLiteral("virtio"), QStringLiteral("vga"),
            QStringLiteral("vmvga")};
}

QVariantList videoModelOptions()
{
    // 每个显卡型号的展示名与简短说明；顺序与 videoModels() 一致。
    QVariantList list;
    const auto add = [&list](const QString &value, const QString &label,
                             const QString &tag, const QString &description) {
        QVariantMap item;
        item.insert(QStringLiteral("value"), value);
        item.insert(QStringLiteral("label"),
                    QCoreApplication::translate("vmconfiglogic", label.toUtf8().constData()));
        item.insert(QStringLiteral("tag"),
                    QCoreApplication::translate("vmconfiglogic", tag.toUtf8().constData()));
        item.insert(QStringLiteral("description"),
                    QCoreApplication::translate("vmconfiglogic", description.toUtf8().constData()));
        list << item;
    };
    add(QStringLiteral("qxl"), QStringLiteral("QXL"), QStringLiteral("推荐"),
        QStringLiteral("SPICE 默认，支持动态分辨率与多屏"));
    add(QStringLiteral("virtio"), QStringLiteral("Virtio"), QStringLiteral("高性能"),
        QStringLiteral("性能较好，需客户机安装 virtio 显卡驱动"));
    add(QStringLiteral("vga"), QStringLiteral("标准 VGA"), QStringLiteral("通用兼容"),
        QStringLiteral("兼容性最好，不支持动态分辨率"));
    add(QStringLiteral("vmvga"), QStringLiteral("VMware SVGA"), QStringLiteral("升级可见"),
        QStringLiteral("升级时仍显示文本控制台；KVM 下仅支持放大分辨率，缩小受限，建议改用 QXL/Virtio"));
    return list;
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

QString videoModelError(const QString &model)
{
    if (!videoModels().contains(model))
        return QStringLiteral("不支持的显卡型号：%1").arg(model);
    return QString();
}

QString nextDiskTarget(const QStringList &existingTargets)
{
    for (char letter = 'a'; letter <= 'z'; ++letter) {
        const QString candidate = QStringLiteral("vd%1").arg(QLatin1Char(letter));
        if (!existingTargets.contains(candidate))
            return candidate;
    }
    return QString();
}

QString diskVolumeName(const QString &domainName, const QStringList &existingVolumes)
{
    for (int index = 1; index < 1000; ++index) {
        const QString candidate =
            QStringLiteral("%1-disk%2.qcow2").arg(domainName).arg(index);
        if (!existingVolumes.contains(candidate))
            return candidate;
    }
    return QString();
}

} // namespace vmconfiglogic
