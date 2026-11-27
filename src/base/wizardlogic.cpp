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
    return os == xmlbuilder::OsFamily::Linux ? 2048 : 4096;
}

Limits limitsFor(xmlbuilder::OsFamily os, int hostCpus, qint64 hostMemMiB)
{
    Limits limits;
    limits.vcpuMax = qMax(1, hostCpus);
    limits.vcpuDefault = qMin(recommendedVcpu(hostCpus), limits.vcpuMax);

    const qint64 memMax = qBound<qint64>(qint64(512), hostMemMiB, qint64(1024 * 1024));   // 上限 1 TiB，防溢出
    limits.memoryMaxMiB = static_cast<int>(memMax);
    limits.memoryDefaultMiB = qMin(recommendedMemoryMiB(os), limits.memoryMaxMiB);
    limits.memoryMinMiB = os == xmlbuilder::OsFamily::Windows11 ? 4096 : 512;
    if (limits.memoryMinMiB > limits.memoryMaxMiB)
        limits.memoryMinMiB = limits.memoryMaxMiB;

    limits.diskDefaultGiB = os == xmlbuilder::OsFamily::Linux ? 30 : 64;
    limits.diskMinGiB = os == xmlbuilder::OsFamily::Windows11 ? 64 : 1;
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

    if (!hasEnoughSpace(spec.diskSizeGiB, poolFreeGiB))
        result.errors << QStringLiteral("所选存储位置空间不足");

    return result;
}

} // namespace wizardlogic
