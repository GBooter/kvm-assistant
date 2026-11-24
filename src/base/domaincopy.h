#ifndef DOMAINCOPY_H
#define DOMAINCOPY_H

// M3a-D4 克隆/迁移纯逻辑：名称校验、新 UUID/MAC、XML 重写、空间预检。
// 不调用 libvirt；字节级复制由 LibvirtWriter 完成。

#include "base/libvirttypes.h"

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

namespace domaincopy {

QString nameError(const QString &name, const QStringList &existingNames);
QString newUuid();

// 本地管理地址（02:... 的本地位），由种子与序号决定，便于测试复现且克隆之间不重复。
QString macForSeed(quint32 seed, int index);
bool isValidMac(const QString &mac);

QString nvramPathFor(const QString &name);

// 克隆：改 name/uuid/磁盘路径/MAC/nvram 路径；保留其他 XML。
QString rewriteForClone(const QString &xml, const QString &newName, const QString &newUuid,
                        const QHash<QString, QString> &diskPathMap, quint32 macSeed,
                        QString *error);

// 迁移：只改磁盘 source 路径，保留 name/uuid/MAC/nvram。
QString rewriteDiskPaths(const QString &xml, const QHash<QString, QString> &diskPathMap,
                         QString *error);

// 克隆快照元数据：改内嵌 domain 的 name/uuid 与磁盘路径，供 REDEFINE 重新登记。
QString rewriteSnapshotForClone(const QString &snapshotXml, const QString &newDomainName,
                                const QString &newUuid,
                                const QHash<QString, QString> &diskPathMap, QString *error);

// 预检：按各盘实际占用（GiB 向上取整）求和；available 不足时返回中文原因。
qint64 requiredGiB(const QVector<libvirtdata::DiskInfo> &disks);
QString spaceError(qint64 availableGiB, qint64 requiredGiB);

} // namespace domaincopy

#endif // DOMAINCOPY_H
