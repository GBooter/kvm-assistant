#include "configtransaction.h"

void ConfigTransaction::setApplied(const QString &key, const QString &label,
                                   const QString &value)
{
    Entry &entry = m_entries[key];
    entry.label = label;
    entry.applied = value;
    entry.pending = value;
    entry.hasPending = false;
}

void ConfigTransaction::setPending(const QString &key, const QString &value)
{
    Entry &entry = m_entries[key];
    if (entry.label.isEmpty())
        entry.label = key;
    entry.pending = value;
    entry.hasPending = entry.pending != entry.applied;
}

void ConfigTransaction::revert()
{
    for (Entry &entry : m_entries) {
        entry.pending = entry.applied;
        entry.hasPending = false;
    }
}

void ConfigTransaction::markApplied()
{
    for (Entry &entry : m_entries) {
        entry.applied = entry.pending;
        entry.hasPending = false;
    }
}

void ConfigTransaction::clear()
{
    m_entries.clear();
}

bool ConfigTransaction::isDirty() const
{
    for (const Entry &entry : m_entries) {
        if (entry.hasPending)
            return true;
    }
    return false;
}

bool ConfigTransaction::hasKey(const QString &key) const
{
    return m_entries.contains(key);
}

QString ConfigTransaction::appliedValue(const QString &key) const
{
    return m_entries.value(key).applied;
}

QString ConfigTransaction::pendingValue(const QString &key) const
{
    const Entry entry = m_entries.value(key);
    return entry.hasPending ? entry.pending : entry.applied;
}

QStringList ConfigTransaction::dirtyKeys() const
{
    QStringList keys;
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
        if (it->hasPending)
            keys << it.key();
    }
    return keys;
}

QString ConfigTransaction::previewText() const
{
    QStringList parts;
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
        if (!it->hasPending)
            continue;
        parts << QStringLiteral("%1：%2 → %3").arg(it->label, it->applied, it->pending);
    }
    if (parts.isEmpty())
        return QStringLiteral("无未应用修改");
    return parts.join(QStringLiteral("；"));
}
