#ifndef KVM_CONSOLE_ISO_CONTROL_H
#define KVM_CONSOLE_ISO_CONTROL_H

// 1.5.0 阶段4：一体化控制台更换 ISO 的纯逻辑层。
// 不依赖 spice / libvirt / QWidget，可无条件编译并单测。
// 候选来源：isolibrary 目录扫描 + libvirt 池内 .iso 卷；按路径去重。
// 光驱判定复用 vmdetailpage 的同款规则：disks 中存在 device == "cdrom"。

#include "base/isolibrary.h"
#include "base/libvirttypes.h"

#include <QDateTime>
#include <QString>
#include <QVector>

namespace console {

struct IsoCandidate {
    QString path;
    QString fileName;
    QString source;
    QDateTime modified;
};

enum class MediaCommand {
    None,
    Mount,
    Eject,
};

// disks 中是否有光驱。
bool domainHasCdrom(const QVector<libvirtdata::DiskInfo> &disks);
// 当前挂载的 ISO 路径；无光驱或未挂载返回空串。
QString mountedIsoPath(const QVector<libvirtdata::DiskInfo> &disks);

// 合并扫描结果与池内 .iso 卷，按 path 去重（扫描结果优先）。
QVector<IsoCandidate> collectIsoCandidates(
    const QVector<isolibrary::IsoEntry> &scanned,
    const QVector<libvirtdata::PoolDetail> &pools);

// 按文件名/路径/来源做大小写不敏感子串过滤；空 query 返回全部。
// 结果按修改时间倒序（无修改时间的池内卷排后），稳定排序。
QVector<IsoCandidate> filterIsoCandidates(const QVector<IsoCandidate> &candidates,
                                          const QString &query);

// 候选展示文案：文件名 + 来源。
QString candidateLabel(const IsoCandidate &candidate);

// 有光驱即可换介质（关机/运行/暂停均支持热换）；未知状态禁用兜底。
bool canChangeMedia(bool hasCdrom, vmstate::PowerState state);

} // namespace console

#endif // KVM_CONSOLE_ISO_CONTROL_H
