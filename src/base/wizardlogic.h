#ifndef WIZARDLOGIC_H
#define WIZARDLOGIC_H

// M2-④ 向导纯逻辑（方案 §2.3 第 2/3 步）。
// 只做资源推荐、下限与空间校验，不含 UI；UI 只负责取值与展示错误。

#include "base/xmlbuilder.h"

#include <QString>
#include <QStringList>
#include <QUrl>

namespace wizardlogic {

struct Limits {
    int vcpuMin = 1;
    int vcpuMax = 1;
    int vcpuDefault = 1;
    int memoryMinMiB = 512;
    int memoryMaxMiB = 1024;
    int memoryDefaultMiB = 1024;
    qint64 diskMinGiB = 1;
    qint64 diskDefaultGiB = 30;
};

// 推荐 CPU = 宿主一半，限制在 2~4；宿主不足 2 核时按实际核数。
int recommendedVcpu(int hostCpus);
int recommendedMemoryMiB(xmlbuilder::OsFamily os);

Limits limitsFor(xmlbuilder::OsFamily os, int hostCpus, qint64 hostMemMiB);

struct Validation {
    QStringList errors;
    QStringList warnings;
    bool ok() const { return errors.isEmpty(); }
};

// existingNames 用于重名检测；poolFreeGiB 为所选存储位置实时可用空间。
Validation validate(const xmlbuilder::DomainSpec &spec, int hostCpus,
                    qint64 hostMemMiB, qint64 poolFreeGiB,
                    const QStringList &existingNames);

bool hasEnoughSpace(qint64 diskGiB, qint64 freeGiB);

// qemu 以 libvirt-qemu 用户运行；文件需 other-read、各级父目录需 other-execute。
bool pathAccessibleToOthers(const QString &path);
bool needsImportForQemu(const QString &isoPath);

// M3a-⑨：拖拽 ISO 入口校验（本地、单文件、非目录、.iso）。
// 返回空串表示可接受；否则为面向用户的中文原因。
QString dropIsoError(const QList<QUrl> &urls);

} // namespace wizardlogic

#endif // WIZARDLOGIC_H
