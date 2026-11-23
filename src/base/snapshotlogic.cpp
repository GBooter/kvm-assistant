#include "snapshotlogic.h"

#include <QHash>

#include <functional>

namespace snapshotlogic {

namespace {

QString escapeXml(const QString &value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
    escaped.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
    escaped.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
    escaped.replace(QLatin1Char('"'), QStringLiteral("&quot;"));
    return escaped;
}

} // namespace

QVector<Node> buildTree(const QVector<libvirtdata::SnapshotInfo> &flat, QStringList *orphans)
{
    QVector<Node> nodes;
    nodes.reserve(flat.size());

    QHash<QString, int> indexByName;
    for (int i = 0; i < flat.size(); ++i) {
        Node node;
        node.info = flat.at(i);
        indexByName.insert(node.info.name, i);
        nodes.append(node);
    }

    QVector<Node> roots;
    QVector<int> rootIndexes;
    for (int i = 0; i < nodes.size(); ++i) {
        const QString parent = nodes.at(i).info.parent;
        if (parent.isEmpty()) {
            rootIndexes.append(i);
            continue;
        }
        const auto it = indexByName.constFind(parent);
        if (it == indexByName.constEnd() || it.value() == i) {
            if (orphans)
                *orphans << nodes.at(i).info.name;
            rootIndexes.append(i);
        }
    }

    // 先构建子关系，再自根递归组装，避免边组装边扩容导致引用失效。
    QHash<int, QVector<int>> childrenOf;
    for (int i = 0; i < nodes.size(); ++i) {
        const QString parent = nodes.at(i).info.parent;
        if (parent.isEmpty())
            continue;
        const auto it = indexByName.constFind(parent);
        if (it != indexByName.constEnd() && it.value() != i)
            childrenOf[it.value()].append(i);
    }

    std::function<Node(int)> take = [&](int index) {
        Node node;
        node.info = nodes.at(index).info;
        for (int child : childrenOf.value(index))
            node.children.append(take(child));
        return node;
    };

    for (int index : rootIndexes)
        roots.append(take(index));
    return roots;
}

QString snapshotXml(const QString &name, const QString &description, bool includeMemory)
{
    QString xml = QStringLiteral("<domainsnapshot><name>%1</name>").arg(escapeXml(name));
    if (!description.isEmpty())
        xml += QStringLiteral("<description>%1</description>").arg(escapeXml(description));
    if (includeMemory)
        xml += QStringLiteral("<memory snapshot='internal'/>");
    xml += QStringLiteral("</domainsnapshot>");
    return xml;
}

QString nameError(const QString &name, const QStringList &existingNames)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        return QStringLiteral("快照名称不能为空");
    if (trimmed.size() > 128)
        return QStringLiteral("快照名称不能超过 128 个字符");
    if (trimmed.contains(QLatin1Char('/')))
        return QStringLiteral("快照名称不能包含斜杠");
    if (existingNames.contains(trimmed))
        return QStringLiteral("快照名称已存在：%1").arg(trimmed);
    return QString();
}

QString deleteWarning(const libvirtdata::SnapshotInfo &info, int childCount)
{
    QString text = QStringLiteral("确定删除快照「%1」？").arg(info.name);
    if (childCount > 0) {
        text += QStringLiteral("\n该快照有 %1 个子快照；删除后子快照会保留并提升挂接，"
                               "仅释放被删快照独占的数据。")
                    .arg(childCount);
    }
    if (info.current)
        text += QStringLiteral("\n当前快照被删除后，将标记回退到父级。");
    return text;
}

QString revertWarning(bool includesMemory, bool active)
{
    if (!active)
        return QStringLiteral("确定回滚？虚拟机当前状态将被快照状态覆盖。");
    if (includesMemory)
        return QStringLiteral("确定回滚？虚拟机将恢复到快照中保存的运行状态。");
    return QStringLiteral("确定回滚？该快照不含内存状态，回滚后虚拟机会自动关机，"
                          "需手动开机。");
}

} // namespace snapshotlogic
