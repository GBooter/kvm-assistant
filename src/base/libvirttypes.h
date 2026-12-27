#ifndef LIBVIRTTYPES_H
#define LIBVIRTTYPES_H

// M2-B 只读数据模型与诊断（方案 §4.2）。
// 不包含 libvirt 头文件：状态用整数映射，保证纯逻辑单测不需要链接 libvirt。

#include "base/vmstate.h"

#include <QDateTime>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QVector>

namespace libvirtdata {

struct DomainInfo {
    QString name;
    QString uuid;
    vmstate::PowerState state = vmstate::PowerState::Unknown;
    int vcpu = 0;
    int memoryMiB = 0;
    QString ip;
    QString note;
    bool autostart = false;
    // 仅关机态读取（供重命名预置灰）：UEFI 域改名后 NVRAM 不会同步。
    bool uefi = false;
};

struct PoolInfo {
    QString name;
    QString path;
    bool active = false;
    bool autostart = false;
    qint64 capacityGiB = 0;
    qint64 availableGiB = 0;
};

struct NetworkInfo {
    QString name;
    bool active = false;
    bool autostart = false;
    QString cidr; // IPv4 网段（如 192.168.122.0/24），无法解析时为空
    QString kind; // nat / hostonly / private / other（见 netlogic::networkKindFromXml）
};

struct Snapshot {
    QVector<DomainInfo> domains;
    QVector<PoolInfo> pools;
    QVector<NetworkInfo> networks;
};

// ---- M3a 配置中心只读模型 ----

struct DiskInfo {
    QString target;       // vda / sda
    QString bus;          // virtio / sata / scsi
    QString device;       // disk / cdrom
    QString format;       // qcow2 / raw
    QString path;
    qint64 capacityGiB = 0;
    qint64 allocationGiB = 0;
    bool discard = false; // driver discard='unmap'
};

struct NicInfo {
    QString mac;
    QString model;
    QString type;     // network / bridge
    QString source;   // 网络名或桥名
    QString ip;       // 运行中按 MAC 匹配的 DHCP 租约地址（只读，可能为空）
};

struct DomainDetail {
    QString name;
    QString uuid;
    vmstate::PowerState state = vmstate::PowerState::Unknown;
    int vcpu = 0;
    int memoryMiB = 0;
    bool uefi = false;
    bool hasRawDisk = false;
    bool hasHostdev = false;
    bool autostart = false;
    bool hasManagedSave = false;
    int snapshotCount = 0;
    QString note;
    QVector<DiskInfo> disks;
    QVector<NicInfo> nics;
    QStringList bootOrder;
    QString videoModel;
    bool spice = false;
    QString spiceListen;
    int spicePort = 0;
    QString ip;   // 运行中域的 NAT 租约地址（只读）
};

struct SnapshotInfo {
    QString name;
    QString description;
    QDateTime createdAt;
    bool current = false;
    bool includesMemory = false;
    QString parent;
};

struct PoolVolumeInfo {
    QString name;
    QString path;
    QString format;
    qint64 capacityGiB = 0;
    qint64 allocationGiB = 0;
    QStringList usedBy;   // 引用该卷的域名
};

struct PoolDetail {
    QString name;
    QString path;
    bool active = false;
    bool autostart = false;
    qint64 capacityGiB = 0;
    qint64 availableGiB = 0;
    QVector<PoolVolumeInfo> volumes;
};

// 快照内容比较（纯函数）：用于周期性刷新去重，避免无变化 emit 导致 UI 全量重建。
bool sameDomainInfo(const DomainInfo &left, const DomainInfo &right);
bool sameSnapshot(const Snapshot &left, const Snapshot &right);

// virDomainState：0 NOSTATE / 1 RUNNING / 2 BLOCKED / 3 PAUSED / 4 SHUTDOWN
// / 5 SHUTOFF / 6 CRASHED / 7 PMSUSPENDED。
vmstate::PowerState stateFromLibvirt(int state);

enum class ConnectionProblem {
    None,
    UriUnsupported,
    ServiceUnavailable,
    PermissionDenied,
    Unknown,
};

ConnectionProblem classifyOpenError(const QString &message);
QString connectionMessage(ConnectionProblem problem, const QString &detail);

} // namespace libvirtdata

Q_DECLARE_METATYPE(libvirtdata::Snapshot)
Q_DECLARE_METATYPE(libvirtdata::DomainDetail)
Q_DECLARE_METATYPE(libvirtdata::SnapshotInfo)
Q_DECLARE_METATYPE(libvirtdata::PoolDetail)

#endif // LIBVIRTTYPES_H
