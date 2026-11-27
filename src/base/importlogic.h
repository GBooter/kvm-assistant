#ifndef IMPORTLOGIC_H
#define IMPORTLOGIC_H

// M3a-⑪ 导入恢复纯逻辑：备份目录校验、磁盘映射、默认新名称、空间预检与卷命名。
// 不调用 libvirt，不做实际复制；实现为 header-only，供 writer 与单元测试共用。

#include "base/exportlogic.h"

#include <QByteArray>
#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QString>
#include <QStringList>
#include <QVector>

namespace importlogic {

struct DiskMapping {
    QString sourcePath;   // 备份 domain.xml 中的原磁盘路径
    QString filePath;     // 备份目录内的实际文件
    QString dev;          // vda / sda
};

struct BackupInfo {
    bool ok = false;
    QString error;
    QString xml;          // domain.xml 原文
    QString domainName;   // 备份中的虚拟机名称
    bool uefi = false;
    QVector<DiskMapping> disks;
};

// 校验备份目录：必须有可解析的 domain.xml 与全部磁盘文件。
// 磁盘按 XML 顺序映射到 <域名>-<序号>.qcow2；找不到时回退为原文件名。
inline BackupInfo inspectBackupDir(const QString &dir)
{
    BackupInfo info;
    const QFileInfo dirInfo(dir);
    if (!dirInfo.exists() || !dirInfo.isDir()) {
        info.error = QStringLiteral("备份目录不存在：%1").arg(dir);
        return info;
    }
    const QString baseDir = dirInfo.absoluteFilePath();

    QFile xmlFile(QDir(baseDir).filePath(QStringLiteral("domain.xml")));
    if (!xmlFile.open(QIODevice::ReadOnly)) {
        info.error = QStringLiteral("备份缺少 domain.xml：%1").arg(baseDir);
        return info;
    }
    info.xml = QString::fromUtf8(xmlFile.readAll());
    xmlFile.close();

    QDomDocument doc;
    if (!doc.setContent(info.xml)) {
        info.error = QStringLiteral("备份 domain.xml 解析失败");
        return info;
    }
    const QDomElement root = doc.documentElement();
    if (root.tagName() != QLatin1String("domain")) {
        info.error = QStringLiteral("备份 domain.xml 根元素不是 domain");
        return info;
    }
    info.domainName =
        root.firstChildElement(QStringLiteral("name")).text().trimmed();
    if (info.domainName.isEmpty()) {
        info.error = QStringLiteral("备份 domain.xml 缺少虚拟机名称");
        return info;
    }
    const QDomElement os = root.firstChildElement(QStringLiteral("os"));
    info.uefi = !os.firstChildElement(QStringLiteral("nvram")).isNull()
                || info.xml.contains(QStringLiteral("pflash"));

    const QVector<exportlogic::DiskSource> sources =
        exportlogic::diskSourcesFromXml(info.xml);
    if (sources.isEmpty()) {
        info.error = QStringLiteral("备份 domain.xml 中没有可恢复的本地磁盘");
        return info;
    }

    QStringList missing;
    const QDir dirObj(baseDir);
    for (int i = 0; i < sources.size(); ++i) {
        DiskMapping mapping;
        mapping.sourcePath = sources.at(i).path;
        mapping.dev = sources.at(i).dev;

        const QString preferred = dirObj.filePath(
            QStringLiteral("%1-%2.qcow2").arg(info.domainName).arg(i + 1));
        if (QFileInfo(preferred).isFile()) {
            mapping.filePath = preferred;
        } else {
            const QString fallback =
                dirObj.filePath(QFileInfo(sources.at(i).path).fileName());
            if (QFileInfo(fallback).isFile())
                mapping.filePath = fallback;
        }
        if (mapping.filePath.isEmpty())
            missing << QFileInfo(preferred).fileName();
        else
            info.disks.append(mapping);
    }
    if (!missing.isEmpty()) {
        info.error = QStringLiteral("备份缺少磁盘文件：%1")
                         .arg(missing.join(QStringLiteral("、")));
        return info;
    }

    info.ok = true;
    return info;
}

// 默认恢复名：<原名>-restored；与 existing 重名时追加 -2、-3…
inline QString defaultRestoreName(const QString &original, const QStringList &existing)
{
    QString base = original.trimmed();
    if (base.isEmpty())
        base = QStringLiteral("imported");
    const QString stem = base + QStringLiteral("-restored");
    if (!existing.contains(stem))
        return stem;
    for (int suffix = 2; suffix < 1000; ++suffix) {
        const QString candidate =
            QStringLiteral("%1-%2").arg(stem).arg(suffix);
        if (!existing.contains(candidate))
            return candidate;
    }
    return stem;
}

// 池内目标卷名：<新名>-disk<序号>.qcow2；重名追加 -2、-3…
inline QString volumeName(const QString &newName, int index, const QStringList &existing)
{
    QString stem = newName.trimmed();
    stem.replace(QLatin1Char('/'), QLatin1Char('_'));
    stem.replace(QLatin1Char('\\'), QLatin1Char('_'));
    if (stem.isEmpty())
        stem = QStringLiteral("imported");

    const QString base =
        QStringLiteral("%1-disk%2.qcow2").arg(stem).arg(index);
    if (!existing.contains(base))
        return base;
    for (int suffix = 2; suffix < 1000; ++suffix) {
        const QString candidate =
            QStringLiteral("%1-disk%2-%3.qcow2").arg(stem).arg(index).arg(suffix);
        if (!existing.contains(candidate))
            return candidate;
    }
    return base;
}

// 字节数向上取整为 GiB。
inline qint64 requiredGiB(qint64 bytes)
{
    constexpr qint64 GiB = 1024LL * 1024 * 1024;
    if (bytes <= 0)
        return 0;
    return (bytes + GiB - 1) / GiB;
}

inline QString spaceError(qint64 availableBytes, qint64 requiredBytesValue)
{
    if (availableBytes >= requiredBytesValue)
        return QString();
    constexpr double GiB = 1024.0 * 1024.0 * 1024.0;
    return QStringLiteral("目标存储池空间不足：需要约 %1 GiB，可用 %2 GiB")
        .arg(requiredBytesValue / GiB, 0, 'f', 2)
        .arg(availableBytes / GiB, 0, 'f', 2);
}

// 读取 qcow2 头的虚拟容量；非 qcow2 或读取失败返回 0。
inline qint64 qcow2VirtualSize(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return 0;
    const QByteArray header = file.read(32);
    if (header.size() < 32)
        return 0;
    const uchar *bytes = reinterpret_cast<const uchar *>(header.constData());
    if (bytes[0] != 'Q' || bytes[1] != 'F' || bytes[2] != 'I' || bytes[3] != 0xfb)
        return 0;
    qint64 size = 0;
    for (int i = 24; i < 32; ++i)
        size = (size << 8) | bytes[i];
    return size > 0 ? size : 0;
}

} // namespace importlogic

#endif // IMPORTLOGIC_H
