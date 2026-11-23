#ifndef SNAPSHOTLOGIC_H
#define SNAPSHOTLOGIC_H

// M3a-D2 快照纯逻辑：树构建、创建 XML、名称/文案校验。
// 不调用 libvirt，便于单元测试；读写由 LibvirtReader/Writer 承担。

#include "base/libvirttypes.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace snapshotlogic {

struct Node {
    libvirtdata::SnapshotInfo info;
    QVector<Node> children;
};

// 按 parent 字段组装树；父节点缺失的条目提升为根并记入 orphans。
QVector<Node> buildTree(const QVector<libvirtdata::SnapshotInfo> &flat,
                        QStringList *orphans = nullptr);

// 内部快照 XML；includeMemory=true 时请求内存状态（运行中的 BIOS 域）。
QString snapshotXml(const QString &name, const QString &description, bool includeMemory);

// 名称校验：空、过长、含斜杠、重名均拒绝；返回空串表示合法。
QString nameError(const QString &name, const QStringList &existingNames);

// 删除确认文案：子快照保留并提升挂接（实测 E4，不是合并入父）。
QString deleteWarning(const libvirtdata::SnapshotInfo &info, int childCount);

// 回滚确认文案：运行中回滚到磁盘快照会关机；含内存快照会恢复运行态。
QString revertWarning(bool includesMemory, bool active);

} // namespace snapshotlogic

#endif // SNAPSHOTLOGIC_H
