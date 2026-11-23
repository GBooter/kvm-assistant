#ifndef LIBVIRTSERVICE_H
#define LIBVIRTSERVICE_H

// M2-B/C 门面：主线程只与 LibvirtService 交互，所有 libvirt 调用在专属线程执行。
// 列表轮询走只读长连接；写操作在 worker 内临时打开 RW 短连接，用完即关。

#include "base/libvirttypes.h"
#include "base/libvirtwriter.h"

#include <QObject>
#include <QStringList>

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

    // M2-C1~C5 写操作：全部转交工作线程，主线程不阻塞。
    void startDomain(const QString &name);
    void shutdownDomain(const QString &name);
    void forceOffDomain(const QString &name);
    void pauseDomain(const QString &name);
    void resumeDomain(const QString &name);
    void rebootDomain(const QString &name);
    void saveState(const QString &name);
    void restoreState(const QString &name);
    void discardSavedState(const QString &name);
    void renameDomain(const QString &oldName, const QString &newName);
    void setNote(const QString &name, const QString &note);
    void removeDomain(const QString &name, bool removeDisks);
    void sendKey(const QString &name, const QString &combo);
    void changeMedia(const QString &name, const QString &isoPath);
    void startDomains(const QStringList &names);
    void shutdownDomains(const QStringList &names);
    void createDomain(const libvirtwrite::CreatePlan &plan);

signals:
    void snapshotReady(libvirtdata::Snapshot snapshot);
    void connectionChanged(bool connected, const QString &message);
    void domainStateChanged(const QString &name, int state);
    void operationFinished(bool ok, const QString &message);
    void importProgress(int percent, const QString &message);
    void domainCreated(bool ok, const QString &message, const QString &domainName);

private:
    LibvirtWorker *m_worker = nullptr;
};

#endif // LIBVIRTSERVICE_H
