#ifndef KVM_ASSISTANT_MAINWINDOW_H
#define KVM_ASSISTANT_MAINWINDOW_H

#include <DMainWindow>

DWIDGET_USE_NAMESPACE

class MainWindow : public DMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
};

#endif // KVM_ASSISTANT_MAINWINDOW_H
