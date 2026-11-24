#ifndef VMCONFIGLOGIC_H
#define VMCONFIGLOGIC_H

// M3a-D5 计算/网络/引导纯逻辑：校验与网卡设备 XML 生成。
// 不调用 libvirt。

#include <QString>
#include <QStringList>

namespace vmconfiglogic {

QStringList nicModels();
QStringList bootDevices();

QString computeError(int vcpu, int memoryMiB, int hostCores, int hostMemoryMiB);
QString nicError(int existingCount, const QString &model, const QString &mac);
QString nicXml(const QString &model, const QString &mac, const QString &network,
               QString *error);
QString bootOrderError(const QStringList &devices);

} // namespace vmconfiglogic

#endif // VMCONFIGLOGIC_H
