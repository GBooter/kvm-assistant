#ifndef KVM_ASSISTANT_MAINWINDOW_H
#define KVM_ASSISTANT_MAINWINDOW_H

#include <DMainWindow>

DWIDGET_USE_NAMESPACE

class AppConfig;

class MainWindow : public DMainWindow
{
    Q_OBJECT

public:
    // envPage/vmPage/storagePage 为空时保留占位，便于测试或降级运行。
    // config 为空时禁用设置项；帮助与 DTK 自带的主题/关于/退出仍可用。
    explicit MainWindow(QWidget *envPage = nullptr, QWidget *vmPage = nullptr,
                        QWidget *storagePage = nullptr, AppConfig *config = nullptr,
                        QWidget *parent = nullptr);

private:
    void openSettings();

    AppConfig *m_config = nullptr;
};

#endif // KVM_ASSISTANT_MAINWINDOW_H
