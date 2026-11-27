#ifndef EXPORTLOGIC_H
#define EXPORTLOGIC_H

// M3a-⑩ 备份导出纯逻辑：磁盘枚举、目标文件命名、空间预检、失败清理决策。
// 不调用 libvirt，不做实际文件复制；供 libvirtwriter 与单元测试共用。
// 实现为 header-only，避免给所有已编译 libvirtwriter.cpp 的测试目标逐个追加源文件。

#include <QDomDocument>
#include <QString>
#include <QStringList>
#include <QVector>

namespace exportlogic {

struct DiskSource {
    QString path;
    QString dev;
};

// 按 XML 顺序返回 device='disk' 且 type='file' 的磁盘；跳过光驱与网络盘。
inline QVector<DiskSource> diskSourcesFromXml(const QString &xml)
{
    QVector<DiskSource> disks;
    QDomDocument doc;
    if (!doc.setContent(xml))
        return disks;

    const QDomNodeList nodes = doc.elementsByTagName(QStringLiteral("disk"));
    for (int i = 0; i < nodes.size(); ++i) {
        const QDomElement disk = nodes.at(i).toElement();
        if (disk.attribute(QStringLiteral("device")) != QLatin1String("disk"))
            continue;
        if (disk.attribute(QStringLiteral("type")) != QLatin1String("file"))
            continue;
        const QDomElement source = disk.firstChildElement(QStringLiteral("source"));
        const QString path = source.attribute(QStringLiteral("file"));
        if (path.isEmpty())
            continue;
        DiskSource item;
        item.path = path;
        item.dev = disk.firstChildElement(QStringLiteral("target"))
                       .attribute(QStringLiteral("dev"));
        disks.append(item);
    }
    return disks;
}

// 目标文件名：<域名>-<盘序>.qcow2（盘序从 1 开始）。
// 域名中的路径分隔符替换为下划线；与 existing 重名时追加 -2、-3…
inline QString exportFileName(const QString &domainName, int index, const QStringList &existing)
{
    QString stem = domainName.trimmed();
    stem.replace(QLatin1Char('/'), QLatin1Char('_'));
    stem.replace(QLatin1Char('\\'), QLatin1Char('_'));
    if (stem.isEmpty())
        stem = QStringLiteral("domain");

    const QString base = QStringLiteral("%1-%2.qcow2").arg(stem).arg(index);
    if (!existing.contains(base))
        return base;

    for (int suffix = 2; suffix < 1000; ++suffix) {
        const QString candidate =
            QStringLiteral("%1-%2-%3.qcow2").arg(stem).arg(index).arg(suffix);
        if (!existing.contains(candidate))
            return candidate;
    }
    return base;
}

// 各卷 allocation 之和；非正值忽略。
inline qint64 requiredBytes(const QVector<qint64> &allocations)
{
    qint64 total = 0;
    for (qint64 value : allocations) {
        if (value > 0)
            total += value;
    }
    return total;
}

// 剩余空间恰好等于所需即可通过；严格小于才拒绝。
inline bool hasEnoughSpace(qint64 availableBytes, qint64 requiredBytesValue)
{
    return availableBytes >= requiredBytesValue;
}

// 成功不清理；失败/取消返回本次已写文件（含半成品）供删除。
inline QStringList cleanupTargets(bool ok, const QStringList &writtenFiles)
{
    return ok ? QStringList() : writtenFiles;
}

} // namespace exportlogic

#endif // EXPORTLOGIC_H
