#ifndef VMCONFIGDIALOG_H
#define VMCONFIGDIALOG_H

// 虚拟机配置窗口。
//
// 1.3.8 之前配置页是「详情栏的第 5 页」，靠临时改分栏比例把列表挤窄来腾出宽度；
// 用户反馈详情栏整块占位太重，改成独立窗口：列表恢复整宽，配置按需弹出。
// 内容仍是同一个 VmDetailPage，六条 libvirt 信号接线与原先完全一致。

#include <DDialog>

#include <QString>

DWIDGET_USE_NAMESPACE

class VmDetailPage;
class LibvirtService;
class AppConfig;

class VmConfigDialog : public DDialog
{
    Q_OBJECT

public:
    VmConfigDialog(const QString &name, LibvirtService *service, AppConfig *config,
                   QWidget *parent = nullptr);

    QString domainName() const { return m_name; }
    // 底部「更换 ISO」等入口直接落到磁盘分节。
    void showDiskSection();

    // 已打开过同一台时，把已有窗口提到前台（不重复建、不重复请求数据）。
    static VmConfigDialog *reuseOrCreate(const QString &name, LibvirtService *service,
                                         AppConfig *config, QWidget *parent);

private:
    QString m_name;
    VmDetailPage *m_page = nullptr;
};

#endif // VMCONFIGDIALOG_H
