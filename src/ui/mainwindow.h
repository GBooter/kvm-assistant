#ifndef KVM_ASSISTANT_MAINWINDOW_H
#define KVM_ASSISTANT_MAINWINDOW_H

#include <DMainWindow>

DWIDGET_USE_NAMESPACE

class MainWindow : public DMainWindow
{
    Q_OBJECT

public:
    // envPage/vmPage/storagePage 为空时保留占位，便于测试或降级运行。
    explicit MainWindow(QWidget *envPage = nullptr, QWidget *vmPage = nullptr,
                        QWidget *storagePage = nullptr, QWidget *parent = nullptr);
};

#endif // KVM_ASSISTANT_MAINWINDOW_H
