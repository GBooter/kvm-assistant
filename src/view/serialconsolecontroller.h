#ifndef KVM_ASSISTANT_VIEW_SERIALCONSOLECONTROLLER_H
#define KVM_ASSISTANT_VIEW_SERIALCONSOLECONTROLLER_H

// 串口控制台：不依赖客户机图形栈的 VT100 文本通道。
// 客户机升级期间 Xorg/gdm 会重启，SPICE primary 消失导致画面全黑；
// 串口流由 libvirt 直接转发，仍能看见 apt/dnf 的文本输出与报错。

#include <QObject>
#include <QString>
#include <QStringList>

class QThread;
class SerialConsoleWorkerImpl;

class SerialConsoleController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString output READ output NOTIFY outputChanged)
    Q_PROPERTY(bool connected READ isConnected NOTIFY connectedChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QStringList domains READ domains NOTIFY domainsChanged)

public:
    explicit SerialConsoleController(QObject *parent = nullptr);
    ~SerialConsoleController() override;

    QString output() const;
    bool isConnected() const;
    QString status() const;
    QStringList domains() const;

    Q_INVOKABLE void refreshDomains();
    Q_INVOKABLE void open(const QString &domain);
    Q_INVOKABLE void close();
    Q_INVOKABLE void send(const QString &line);

signals:
    void outputChanged();
    void connectedChanged(bool connected);
    void statusChanged();
    void domainsChanged();

private slots:
    void onData(const QByteArray &data);
    void onWorkerConnected(bool connected);
    void onWorkerError(const QString &message);

private:
    QThread *m_thread = nullptr;
    SerialConsoleWorkerImpl *m_worker = nullptr;
    QString m_output;
    QString m_status;
    QStringList m_domains;
    bool m_connected = false;
};

#endif // KVM_ASSISTANT_VIEW_SERIALCONSOLECONTROLLER_H
