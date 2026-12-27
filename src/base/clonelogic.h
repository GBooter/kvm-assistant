#ifndef CLONELOGIC_H
#define CLONELOGIC_H

// M3a-⑫ 链接克隆纯逻辑：基础盘格式校验、qcow2 叠加卷 XML、依赖提示。
// 不调用 libvirt；实现为 header-only，供 writer 与单元测试共用。

#include <QString>

namespace clonelogic {

inline QString escapeXml(const QString &value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
    escaped.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
    escaped.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
    escaped.replace(QLatin1Char('"'), QStringLiteral("&quot;"));
    return escaped;
}

// qcow2 叠加盘可基于 qcow2 或 raw 基础盘；其他格式暂不支持。
inline bool supportedBackingFormat(const QString &format)
{
    return format == QLatin1String("qcow2") || format == QLatin1String("raw");
}

inline QString formatError(const QString &format)
{
    if (supportedBackingFormat(format))
        return QString();
    return QStringLiteral("不支持链接克隆该磁盘格式：%1（仅支持 qcow2/raw 基础盘）")
        .arg(format);
}

// 链接克隆卷：qcow2 目标格式 + backingStore 指向源卷路径。
inline QString linkedVolumeXml(const QString &name, qint64 capacityBytes,
                               const QString &backingPath, const QString &backingFormat)
{
    return QStringLiteral(
               "<volume><name>%1</name><capacity unit='bytes'>%2</capacity>"
               "<target><format type='qcow2'/></target>"
               "<backingStore><path>%3</path><format type='%4'/></backingStore>"
               "<permissions><mode>0660</mode><owner>64055</owner><group>64055</group>"
               "</permissions></volume>")
        .arg(escapeXml(name))
        .arg(capacityBytes)
        .arg(escapeXml(backingPath), escapeXml(backingFormat));
}

inline QString dependencyNote(const QString &sourceName)
{
    return QStringLiteral(
               "链接克隆只创建 qcow2 叠加盘，新虚拟机依赖源虚拟机「%1」的磁盘；"
               "请勿删除源虚拟机或其磁盘，否则克隆将无法启动。"
               "由于 libvirt/QEMU 会锁定可写基础盘，源虚拟机与链接克隆不能同时开机；"
               "需要同时运行请使用完整克隆。")
        .arg(sourceName);
}

} // namespace clonelogic

#endif // CLONELOGIC_H
