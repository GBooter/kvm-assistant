#include "vmorganization.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QStandardPaths>

namespace vmorg {

QString folderId(const Folder &folder)
{
    return folder.id.isEmpty() ? folder.name : folder.id;
}

QJsonObject toJson(const Data &data)
{
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);

    QJsonArray folders;
    for (const Folder &folder : data.folders) {
        QJsonObject item;
        item.insert(QStringLiteral("id"), folderId(folder));
        item.insert(QStringLiteral("name"), folder.name);
        item.insert(QStringLiteral("color"), folder.color);
        if (!folder.parent.isEmpty())
            item.insert(QStringLiteral("parent"), folder.parent);
        folders.append(item);
    }
    root.insert(QStringLiteral("folders"), folders);

    QJsonObject assignments;
    for (auto it = data.assignments.constBegin(); it != data.assignments.constEnd(); ++it) {
        if (!it.key().isEmpty() && !it.value().isEmpty())
            assignments.insert(it.key(), it.value());
    }
    root.insert(QStringLiteral("assignments"), assignments);

    QJsonArray order;
    for (const QString &name : data.order) {
        if (!name.isEmpty())
            order.append(name);
    }
    root.insert(QStringLiteral("order"), order);

    // B6：常用集合。旧文件无此字段 → 读时为空，不影响加载。
    QJsonArray favorites;
    for (const QString &name : data.favorites) {
        if (!name.isEmpty())
            favorites.append(name);
    }
    root.insert(QStringLiteral("favorites"), favorites);
    return root;
}

bool fromJson(const QJsonObject &root, Data *out)
{
    if (!out)
        return false;

    Data result;
    const QJsonArray folders = root.value(QStringLiteral("folders")).toArray();
    QVector<bool> legacyEntry;
    QHash<QString, QString> legacyNameToId;
    for (const QJsonValue &value : folders) {
        const QJsonObject item = value.toObject();
        const QString name = item.value(QStringLiteral("name")).toString();
        if (name.isEmpty() || name == QStringLiteral("未分类"))
            continue;
        const QString explicitId = item.value(QStringLiteral("id")).toString();
        Folder folder;
        folder.name = name;
        folder.color = item.value(QStringLiteral("color")).toString();
        folder.id = explicitId.isEmpty() ? name : explicitId;
        folder.parent = item.value(QStringLiteral("parent")).toString();
        if (folder.parent == folder.id)
            folder.parent.clear();
        result.folders.append(folder);
        legacyEntry.append(explicitId.isEmpty());
        if (!legacyNameToId.contains(name))
            legacyNameToId.insert(name, folder.id);
    }

    // 2.0.0-5 及更早数据：没有 id 字段，parent 存的是父文件夹名称；归一化为父级 id。
    // 新数据显式写 id，parent 已是父级 id，保持原样。
    for (int i = 0; i < result.folders.size() && i < legacyEntry.size(); ++i) {
        Folder &folder = result.folders[i];
        if (!legacyEntry.at(i) || folder.parent.isEmpty())
            continue;
        if (legacyNameToId.contains(folder.parent))
            folder.parent = legacyNameToId.value(folder.parent);
    }

    const QJsonObject assignments = root.value(QStringLiteral("assignments")).toObject();
    for (auto it = assignments.constBegin(); it != assignments.constEnd(); ++it)
        result.assignments.insert(it.key(), it.value().toString());

    const QJsonArray order = root.value(QStringLiteral("order")).toArray();
    for (const QJsonValue &value : order) {
        const QString name = value.toString();
        if (!name.isEmpty())
            result.order.append(name);
    }

    // B6：缺字段（旧 JSON）→ 空数组；去重避免异常文件造成重复。
    const QJsonArray favorites = root.value(QStringLiteral("favorites")).toArray();
    for (const QJsonValue &value : favorites) {
        const QString name = value.toString();
        if (!name.isEmpty() && !result.favorites.contains(name))
            result.favorites.append(name);
    }

    *out = result;
    return true;
}

QString validateFolderName(const QString &name, const QVector<Folder> &existing,
                           const QString &parent)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        return QStringLiteral("文件夹名不能为空");
    if (trimmed == QStringLiteral("未分类") || trimmed == QStringLiteral("全部虚拟机"))
        return QStringLiteral("该名称为系统保留，不可用作文件夹名");
    for (const Folder &folder : existing) {
        if (folder.name == trimmed && folder.parent == parent)
            return QStringLiteral("该文件夹下已存在同名文件夹");
    }
    return QString();
}

void renameDomain(Data *data, const QString &oldName, const QString &newName)
{
    if (!data || oldName.isEmpty() || newName.isEmpty() || oldName == newName)
        return;
    // 归属：改键，值（文件夹名）不变。
    if (data->assignments.contains(oldName)) {
        const QString folder = data->assignments.take(oldName);
        data->assignments.insert(newName, folder);
    }
    // 顺序：原地替换，保持用户拖出来的位置。
    const int index = data->order.indexOf(oldName);
    if (index >= 0)
        data->order[index] = newName;
    // B6：常用同样以域名为键，改名后跟着改。
    const int favIndex = data->favorites.indexOf(oldName);
    if (favIndex >= 0)
        data->favorites[favIndex] = newName;
}

Store::Store(const QString &filePath)
    : m_filePath(filePath)
{
    if (m_filePath.isEmpty())
        m_filePath = defaultFilePath();
}

Data Store::load() const
{
    Data result;
    QFile file(m_filePath);
    if (!file.open(QIODevice::ReadOnly))
        return result;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();
    if (!doc.isObject())
        return result;
    fromJson(doc.object(), &result);
    return result;
}

bool Store::save(const Data &data) const
{
    const QFileInfo info(m_filePath);
    if (!QDir().mkpath(info.absolutePath()))
        return false;
    QFile file(m_filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    const QJsonDocument doc(toJson(data));
    const QByteArray bytes = doc.toJson(QJsonDocument::Indented);
    return file.write(bytes) == bytes.size();
}

QString defaultFilePath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return dir + QStringLiteral("/vm-organization.json");
}

} // namespace vmorg
