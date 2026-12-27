#ifndef VM_ORGANIZATION_H
#define VM_ORGANIZATION_H

// 虚拟机组织数据：用户自定义顺序 + 单层文件夹 + 归属关系。
// 以 JSON 文件持久化在 AppDataLocation，不依赖 DConfig（后端可能不可用）。
// 纯序列化/校验逻辑为静态函数，可单测；文件 IO 单独封装。

#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QVector>

namespace vmorg {

struct Folder {
    QString name;
    QString color; // 十六进制色，如 #0d9488；为空时用默认色。
    QString parent; // 父文件夹 id；空=顶层（旧数据为父文件夹名，加载时归一化为 id）。
    QString id;     // 唯一标识；允许不同父级下存在同名文件夹（旧数据缺省回退 name）。
};

struct Data {
    QVector<Folder> folders;
    QMap<QString, QString> assignments; // 域名 -> 文件夹名（不存在即不归属任何文件夹）
    QStringList order;                   // 用户拖拽后的域名顺序
    // B6：常用（跨文件夹的收藏集合），"常用"虚拟分组据此过滤。
    // 旧 JSON 缺该字段时为空，天然向后兼容。
    QStringList favorites;
};

// 纯逻辑：内存 <-> JSON。未知/损坏字段被忽略，返回 false 仅表示顶层结构非法。
QJsonObject toJson(const Data &data);
bool fromJson(const QJsonObject &root, Data *out);

// 校验：文件夹名非空、无系统保留名、同一父级下不重名；返回空串表示合法。
// parent 为父文件夹 id；空表示顶层。不同父级下允许同名（文件管理器语义）。
QString validateFolderName(const QString &name, const QVector<Folder> &existing,
                           const QString &parent = QString());
// 文件夹唯一标识（旧数据 id 为空时回退 name）。
QString folderId(const Folder &folder);

// 虚拟机重命名后同步迁移归属与顺序（两者都以域名为键，改名后必须跟着改）。
void renameDomain(Data *data, const QString &oldName, const QString &newName);

class Store
{
public:
    explicit Store(const QString &filePath = QString());

    void setFilePath(const QString &path) { m_filePath = path; }
    QString filePath() const { return m_filePath; }

    Data load() const;
    bool save(const Data &data) const;

private:
    QString m_filePath;
};

// 默认持久化路径：AppDataLocation/vm-organization.json。
QString defaultFilePath();

} // namespace vmorg

#endif // VM_ORGANIZATION_H
