#ifndef CONFIGTRANSACTION_H
#define CONFIGTRANSACTION_H

// M3a-D1 配置中心统一事务模型（方案 §2.4）：已应用值 / 待应用值 / 预览 / 恢复。
// 2.0.0 P3：从 src/ui 原样迁入 src/view（语义不变），供 QML 后端 ConfigController 使用；
// 旧 widgets 页仍用 src/ui 副本，P7 删除旧层后只留本份。纯逻辑，不依赖 UI 与 libvirt。

#include <QMap>
#include <QString>
#include <QStringList>

class ConfigTransaction
{
public:
    // 首次登记某项的展示名（如「CPU 核心数」）。
    void setApplied(const QString &key, const QString &label, const QString &value);
    // 修改待应用值；key 未登记时以 key 作为展示名。
    void setPending(const QString &key, const QString &value);
    // 放弃全部未应用修改。
    void revert();
    // 应用成功后把待应用值转为已应用值。
    void markApplied();
    void clear();

    bool isDirty() const;
    bool hasKey(const QString &key) const;
    QString appliedValue(const QString &key) const;
    QString pendingValue(const QString &key) const;

    QStringList dirtyKeys() const;
    // 如「CPU 核心数：2 → 4；内存：4096 → 8192 MiB」。
    QString previewText() const;

private:
    struct Entry {
        QString label;
        QString applied;
        QString pending;
        bool hasPending = false;
    };

    QMap<QString, Entry> m_entries;
};

#endif // CONFIGTRANSACTION_H
