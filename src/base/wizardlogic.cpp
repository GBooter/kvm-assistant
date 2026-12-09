#include "wizardlogic.h"

#include <QDir>
#include <QFileInfo>

namespace wizardlogic {

int recommendedVcpu(int hostCpus)
{
    if (hostCpus <= 0)
        return 1;
    if (hostCpus < 2)
        return hostCpus;
    return qBound(2, hostCpus / 2, 4);
}

int recommendedMemoryMiB(xmlbuilder::OsFamily os)
{
    switch (os) {
    case xmlbuilder::OsFamily::Windows98: return 512;
    case xmlbuilder::OsFamily::WindowsXp: return 1024;
    case xmlbuilder::OsFamily::Windows7:  return 2048;
    case xmlbuilder::OsFamily::Linux:     return 2048;
    case xmlbuilder::OsFamily::Windows10:
    case xmlbuilder::OsFamily::Windows11:
    default:                              return 4096;
    }
}

Limits limitsFor(xmlbuilder::OsFamily os, int hostCpus, qint64 hostMemMiB)
{
    Limits limits;
    limits.vcpuMax = qMax(1, hostCpus);
    limits.vcpuDefault = qMin(recommendedVcpu(hostCpus), limits.vcpuMax);

    const qint64 memMax = qBound<qint64>(qint64(512), hostMemMiB, qint64(1024 * 1024));   // 上限 1 TiB，防溢出
    limits.memoryMaxMiB = static_cast<int>(memMax);
    limits.memoryDefaultMiB = qMin(recommendedMemoryMiB(os), limits.memoryMaxMiB);

    switch (os) {
    case xmlbuilder::OsFamily::Windows98:
        limits.vcpuMax = 1;
        limits.vcpuDefault = 1;
        limits.memoryMinMiB = 64;
        limits.memoryMaxMiB = qMin(limits.memoryMaxMiB, 1024);
        limits.diskDefaultGiB = 8;
        limits.diskMinGiB = 1;
        break;
    case xmlbuilder::OsFamily::WindowsXp:
        limits.vcpuMax = qMin(limits.vcpuMax, 2);
        limits.vcpuDefault = 1;
        limits.memoryMinMiB = 256;
        limits.memoryMaxMiB = qMin(limits.memoryMaxMiB, 4096);
        limits.diskDefaultGiB = 20;
        limits.diskMinGiB = 4;
        break;
    case xmlbuilder::OsFamily::Windows7:
        limits.memoryMinMiB = 1024;
        limits.diskDefaultGiB = 40;
        limits.diskMinGiB = 16;
        break;
    case xmlbuilder::OsFamily::Windows11:
        limits.memoryMinMiB = 4096;
        limits.diskDefaultGiB = 64;
        limits.diskMinGiB = 64;
        break;
    case xmlbuilder::OsFamily::Windows10:
    case xmlbuilder::OsFamily::Linux:
    default:
        limits.memoryMinMiB = 512;
        limits.diskDefaultGiB = os == xmlbuilder::OsFamily::Linux ? 30 : 64;
        limits.diskMinGiB = 1;
        break;
    }

    if (limits.memoryMinMiB > limits.memoryMaxMiB)
        limits.memoryMinMiB = limits.memoryMaxMiB;
    limits.memoryDefaultMiB = qBound(limits.memoryMinMiB, limits.memoryDefaultMiB,
                                     limits.memoryMaxMiB);
    if (limits.vcpuDefault > limits.vcpuMax)
        limits.vcpuDefault = limits.vcpuMax;
    return limits;
}

bool hasEnoughSpace(qint64 diskGiB, qint64 freeGiB)
{
    return diskGiB > 0 && freeGiB >= diskGiB;
}

bool pathAccessibleToOthers(const QString &path)
{
    const QFileInfo file(path);
    if (!file.exists() || !file.isFile())
        return false;
    if (!(file.permissions() & QFileDevice::ReadOther))
        return false;

    QDir dir = file.absoluteDir();
    while (true) {
        const QFileInfo info(dir.absolutePath());
        if (!(info.permissions() & QFileDevice::ExeOther))
            return false;
        if (dir.isRoot())
            break;
        if (!dir.cdUp())
            break;
    }
    return true;
}

bool needsImportForQemu(const QString &isoPath)
{
    return !pathAccessibleToOthers(isoPath);
}

QString dropIsoError(const QList<QUrl> &urls)
{
    if (urls.isEmpty())
        return QStringLiteral("未识别到拖入的文件");
    if (urls.size() > 1)
        return QStringLiteral("一次只能拖入一个 ISO 文件");
    const QUrl &url = urls.first();
    if (!url.isLocalFile())
        return QStringLiteral("仅支持本地文件，不支持链接或网络位置");
    const QFileInfo file(url.toLocalFile());
    if (file.isDir())
        return QStringLiteral("请拖入 ISO 文件，而不是目录");
    if (file.suffix().compare(QStringLiteral("iso"), Qt::CaseInsensitive) != 0)
        return QStringLiteral("仅支持 .iso 镜像文件");
    if (!file.isFile())
        return QStringLiteral("文件不存在或不可读：%1").arg(file.filePath());
    return QString();
}

Validation validate(const xmlbuilder::DomainSpec &spec, int hostCpus,
                    qint64 hostMemMiB, qint64 poolFreeGiB,
                    const QStringList &existingNames)
{
    Validation result;

    const QString nameProblem = xmlbuilder::nameError(spec.name);
    if (!nameProblem.isEmpty())
        result.errors << nameProblem;
    else if (existingNames.contains(spec.name))
        result.errors << QStringLiteral("名称已存在，请换一个");

    if (spec.memoryMiB <= 0)
        result.errors << QStringLiteral("内存必须大于 0");
    else if (spec.memoryMiB > hostMemMiB)
        result.errors << QStringLiteral("内存超过宿主物理内存");
    else if (qint64(spec.memoryMiB) * 100 > hostMemMiB * 80)
        result.warnings << QStringLiteral("内存超过宿主 80%，可能影响宿主流畅度");

    if (spec.vcpu <= 0)
        result.errors << QStringLiteral("CPU 核数必须大于 0");
    else if (spec.vcpu > hostCpus)
        result.errors << QStringLiteral("CPU 核数超过宿主可用核数");

    if (spec.os == xmlbuilder::OsFamily::Windows11) {
        if (spec.memoryMiB < 4096)
            result.errors << QStringLiteral("Windows 11 内存不得低于 4 GiB");
        if (spec.vcpu < 2)
            result.errors << QStringLiteral("Windows 11 CPU 不得少于 2 核");
        if (spec.diskSizeGiB < 64)
            result.errors << QStringLiteral("Windows 11 磁盘不得小于 64 GiB");
    }
    if (spec.os == xmlbuilder::OsFamily::Windows98) {
        if (spec.vcpu > 1)
            result.errors << QStringLiteral("Windows 98 只支持 1 个 CPU");
        if (spec.memoryMiB > 1024)
            result.errors << QStringLiteral("Windows 98 内存不得超过 1 GiB");
        if (spec.diskSizeGiB > 128)
            result.errors << QStringLiteral("Windows 98 磁盘不得超过 128 GiB");
    }
    if (spec.os == xmlbuilder::OsFamily::WindowsXp) {
        if (spec.vcpu > 2)
            result.errors << QStringLiteral("Windows XP 最多支持 2 个 CPU");
        if (spec.memoryMiB > 4096)
            result.errors << QStringLiteral("Windows XP 内存不得超过 4 GiB");
    }

    if (!hasEnoughSpace(spec.diskSizeGiB, poolFreeGiB))
        result.errors << QStringLiteral("所选存储位置空间不足");

    return result;
}

} // namespace wizardlogic
