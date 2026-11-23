#ifndef LIBVIRTREADER_H
#define LIBVIRTREADER_H

// M2-B3 只读读取层（方案 §4.2）。
// 所有函数只调用 libvirt 查询 API，不做任何 define/start/destroy/删除。
// 由 LibvirtWorker 在专属线程调用；连接必须是 qemu:///system。

#include "base/libvirttypes.h"

#include <libvirt/libvirt.h>

namespace libvirtdata {

// 读取域/池/网快照。失败时 error 非空、返回空快照。
Snapshot readSnapshot(virConnectPtr conn, QString *error);

// M3a 配置中心：单域详情、快照列表（扁平，父子关系用 parent 字段）、池与卷及引用。
DomainDetail readDomainDetail(virConnectPtr conn, const QString &name, QString *error);
QVector<SnapshotInfo> readSnapshots(virConnectPtr conn, const QString &name, QString *error);
QVector<PoolDetail> readPools(virConnectPtr conn, QString *error);

// NAT 租约优先；allowAgent=true 时在租约为空后尝试 guest agent（可能阻塞数秒）。
QString domainIp(virConnectPtr conn, virDomainPtr domain, bool allowAgent);

QString lastErrorText();

} // namespace libvirtdata

#endif // LIBVIRTREADER_H
