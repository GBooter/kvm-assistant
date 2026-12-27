#ifndef KVM_ASSISTANT_VIEW_POWERMODEL_H
#define KVM_ASSISTANT_VIEW_POWERMODEL_H

// 2.0.0 P1：电源动作列表模型，暴露给 QML 的 Shell.powerActions。
// 数据来自 console::powercontrol 的权威九项定义（Q1），门控随 VM 状态/保存快照刷新。
// 角色名对齐 QML PowerMenu.qml：itemId / label / danger / separator / enabled。

#include <QAbstractListModel>
#include <QVector>

#include "console/powercontrol.h"

class PowerModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Role {
        ItemIdRole = Qt::UserRole + 1,
        LabelRole,
        DangerRole,
        SeparatorRole,
        EnabledRole,
    };
    Q_ENUM(Role)

    explicit PowerModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // 由 AppController 在选中 VM/状态变化时刷新门控。
    void updateState(vmstate::PowerState state, bool hasSavedState);

    // 默认动作 id（主按钮）：关机→start、运行→shutdown、暂停→resume、已保存→start。
    QString defaultActionId() const;

    // QML 展示辅助（按稳定 itemId 查询，供菜单按状态过滤/分组渲染）。
    Q_INVOKABLE QString labelFor(const QString &itemId) const;
    Q_INVOKABLE bool enabledFor(const QString &itemId) const;
    Q_INVOKABLE bool dangerFor(const QString &itemId) const;

private:
    struct Row {
        console::PowerAction action;
        QString id;
        QString label;
        bool danger;
        bool separator;
        bool enabled;
    };
    QVector<Row> m_rows;
    vmstate::PowerState m_state = vmstate::PowerState::Unknown;
    bool m_hasSavedState = false;
};

#endif // KVM_ASSISTANT_VIEW_POWERMODEL_H
