#ifndef KVM_ASSISTANT_MAINWINDOW_H
#define KVM_ASSISTANT_MAINWINDOW_H

#include <DMainWindow>

DWIDGET_USE_NAMESPACE

class AppConfig;
class ViewerTabBar;
namespace viewer { class ViewerSessionManager; }

class MainWindow : public DMainWindow
{
    Q_OBJECT

public:
    // envPage/vmPage/storagePage 为空时保留占位，便于测试或降级运行。
    // config 为空时禁用设置项；帮助与 DTK 自带的主题/关于/退出仍可用。
    explicit MainWindow(QWidget *envPage = nullptr, QWidget *vmPage = nullptr,
                        QWidget *storagePage = nullptr, AppConfig *config = nullptr,
                        QWidget *parent = nullptr);

    // 单窗口标签页模式：注入会话管理器后主窗口出现显示标签栏。
    // 不注入时行为与旧版完全一致（每台虚拟机独立窗口）。
    void setViewerIntegration(AppConfig *config, viewer::ViewerSessionManager *manager);

private:
    void openSettings();
    void refreshViewerTabs();

    AppConfig *m_config = nullptr;
    ViewerTabBar *m_viewerTabs = nullptr;
    viewer::ViewerSessionManager *m_viewerSessions = nullptr;
};

#endif // KVM_ASSISTANT_MAINWINDOW_H
