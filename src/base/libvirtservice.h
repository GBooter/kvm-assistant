#ifndef LIBVIRTSERVICE_H
#define LIBVIRTSERVICE_H

// M2-B1/B2 门面：主线程只与 LibvirtService 交互，所有 libvirt 调用在专属线程执行。
// 只读：连接使用 virConnectOpenReadOnly("qemu:///system")。

#include "base/libvirttypes.h"

#include <QObject>

class LibvirtWorker;

class LibvirtService : public QObject
{
    Q_OBJECT

public:
    explicit LibvirtService(QObject *parent = nullptr);
    ~LibvirtService() override;

    void start();
    void stop();
    bool isConnected() const;

public slots:
    void refresh();

signals:
    void snapshotReady(libvirtdata::Snapshot snapshot);
    void connectionChanged(bool connected, const QString &message);
    void domainStateChanged(const QString &name, int state);

private:
    LibvirtWorker *m_worker = nullptr;
};

#endif // LIBVIRTSERVICE_H
