#ifndef VMLISTPAGE_H
#define VMLISTPAGE_H

// M2-B4：虚拟机列表页。只读展示，刷新通过信号交给组合根调用 LibvirtService。

#include <QWidget>

class VmListModel;
class QLabel;
class QStackedWidget;
class QTableView;

class VmListPage : public QWidget
{
    Q_OBJECT

public:
    explicit VmListPage(VmListModel *model, QWidget *parent = nullptr);

public slots:
    void setConnectionState(bool connected, const QString &message);

signals:
    void refreshRequested();

private:
    void updateEmptyState();

    VmListModel *m_model = nullptr;
    QLabel *m_status = nullptr;
    QStackedWidget *m_stack = nullptr;
    QTableView *m_view = nullptr;
};

#endif // VMLISTPAGE_H
