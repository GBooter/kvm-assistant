#pragma once

#include <QWidget>

#include "base/viewersession.h"

class QIcon;
class QLabel;
class QTabBar;

// 单窗口标签页模式的标签栏：显示已打开的虚拟机显示会话。
// 只负责展示与发信号，真正的置前/关闭由 MainWindow 转给 ViewerSessionManager。
class ViewerTabBar : public QWidget
{
    Q_OBJECT

public:
    explicit ViewerTabBar(QWidget *parent = nullptr);

    void setSessions(const QVector<viewer::SessionInfo> &sessions);
    QStringList sessionNames() const { return m_names; }

signals:
    void activateRequested(const QString &name);
    void closeRequested(const QString &name);

private:
    void updateTabIcons();

    QTabBar *m_tabs = nullptr;
    QLabel *m_count = nullptr;
    QStringList m_names;
    QIcon m_dotNormal;
    QIcon m_dotSelected;
};
