#ifndef LIBVIRTTYPES_H
#define LIBVIRTTYPES_H

// M2-B 只读数据模型与诊断（方案 §4.2）。
// 不包含 libvirt 头文件：状态用整数映射，保证纯逻辑单测不需要链接 libvirt。

#include "base/vmstate.h"

#include <QMetaType>
#include <QString>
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
};

struct Snapshot {
    QVector<DomainInfo> domains;
    QVector<PoolInfo> pools;
    QVector<NetworkInfo> networks;
};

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

#endif // LIBVIRTTYPES_H
