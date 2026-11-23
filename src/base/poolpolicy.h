#ifndef POOLPOLICY_H
#define POOLPOLICY_H

// M3a-D1 存储池策略：引用检查与删除阻止（方案 §2.4.3 / B16，T-31）。
// 纯逻辑，不调用 libvirt。

#include "base/libvirttypes.h"

#include <QString>

namespace poolpolicy {

// 新建目录池的名称/路径校验；返回空串表示合法。
QString nameError(const QString &name, const QStringList &existingNames);
QString pathError(const QString &path, const QStringList &existingPaths);

// 池被删除前的阻止原因；空串表示可删除（无卷或被卷引用的卷）。
// 有 VM 引用时列出引用方；仅存在未被引用的卷时允许删除但提示会移除定义。
QString deleteBlocker(const libvirtdata::PoolDetail &pool);

// 池容量摘要，用于列表展示。
QString usageSummary(const libvirtdata::PoolDetail &pool);

} // namespace poolpolicy

#endif // POOLPOLICY_H
