#ifndef VMCONFIGLOGIC_H
#define VMCONFIGLOGIC_H

// M3a-D5 计算/网络/引导纯逻辑：校验与网卡设备 XML 生成。
// 不调用 libvirt。

#include <QString>
#include <QStringList>
#include <QVariantList>

namespace vmconfiglogic {

QStringList nicModels();
QStringList bootDevices();
QStringList videoModels();
QVariantList videoModelOptions();

QString computeError(int vcpu, int memoryMiB, int hostCores, int hostMemoryMiB);
QString nicError(int existingCount, const QString &model, const QString &mac);
QString nicXml(const QString &model, const QString &mac, const QString &network,
               QString *error);
QString bootOrderError(const QStringList &devices);
QString videoModelError(const QString &model);

// 下一个可用的 virtio 磁盘设备名（vda、vdb…）与卷名。
QString nextDiskTarget(const QStringList &existingTargets);
QString diskVolumeName(const QString &domainName, const QStringList &existingVolumes);

} // namespace vmconfiglogic

#endif // VMCONFIGLOGIC_H
