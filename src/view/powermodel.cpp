#include "powermodel.h"

PowerModel::PowerModel(QObject *parent)
    : QAbstractListModel(parent)
{
    const auto specs = console::powerActions();
    m_rows.reserve(specs.size());
    for (const auto &spec : specs) {
        m_rows.append(Row{
            spec.action,
            spec.id,
            spec.label,
            spec.danger,
            spec.separatorBefore,
            false,
        });
    }
    updateState(vmstate::PowerState::Unknown, false);
}

int PowerModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QVariant PowerModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return {};
    const Row &row = m_rows.at(index.row());
    switch (role) {
    case ItemIdRole:  return row.id;
    case LabelRole:   return console::actionLabel(row.action, m_state);
    case DangerRole:  return row.danger;
    case SeparatorRole: return row.separator;
    case EnabledRole: return row.enabled;
    default:          return {};
    }
}

QHash<int, QByteArray> PowerModel::roleNames() const
{
    return {
        {ItemIdRole, "itemId"},
        {LabelRole, "label"},
        {DangerRole, "danger"},
        {SeparatorRole, "separator"},
        {EnabledRole, "enabled"},
    };
}

void PowerModel::updateState(vmstate::PowerState state, bool hasSavedState)
{
    const bool stateChanged = (state != m_state) || (hasSavedState != m_hasSavedState);
    m_state = state;
    m_hasSavedState = hasSavedState;
    if (!stateChanged && !m_rows.isEmpty())
        return;
    for (auto &row : m_rows)
        row.enabled = console::isActionEnabled(row.action, state, hasSavedState);
    emit layoutChanged();
}

QString PowerModel::labelFor(const QString &itemId) const
{
    for (const Row &row : m_rows) {
        if (row.id == itemId)
            return console::actionLabel(row.action, m_state);
    }
    return {};
}

bool PowerModel::enabledFor(const QString &itemId) const
{
    for (const Row &row : m_rows) {
        if (row.id == itemId)
            return row.enabled;
    }
    return false;
}

bool PowerModel::dangerFor(const QString &itemId) const
{
    for (const Row &row : m_rows) {
        if (row.id == itemId)
            return row.danger;
    }
    return false;
}

QString PowerModel::defaultActionId() const
{
    switch (m_state) {
    case vmstate::PowerState::Shutoff:
        return QStringLiteral("start"); // 含已保存态（domstate=Shutoff），统一显示启动
    case vmstate::PowerState::Running:
        return QStringLiteral("shutdown");
    case vmstate::PowerState::Paused:
        return QStringLiteral("resume");
    case vmstate::PowerState::Pmsuspended:
    case vmstate::PowerState::Crashed:
        return QStringLiteral("forceoff");
    default:
        return QStringLiteral("start");
    }
}
