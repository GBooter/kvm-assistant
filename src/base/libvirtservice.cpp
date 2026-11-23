#include "libvirtservice.h"

#include "libvirtworker.h"

namespace {

LibvirtWorker::WriteRequest request(LibvirtWorker::WriteRequest::Type type,
                                    const QString &name = QString(),
                                    const QString &arg = QString(),
                                    bool flag = false)
{
    LibvirtWorker::WriteRequest value;
    value.type = type;
    value.name = name;
    value.arg = arg;
    value.flag = flag;
    return value;
}

} // namespace

LibvirtService::LibvirtService(QObject *parent)
    : QObject(parent)
{
    qRegisterMetaType<libvirtdata::Snapshot>("libvirtdata::Snapshot");

    m_worker = new LibvirtWorker(this);
    connect(m_worker, &LibvirtWorker::snapshotReady,
            this, &LibvirtService::snapshotReady, Qt::QueuedConnection);
    connect(m_worker, &LibvirtWorker::connectionChanged,
            this, &LibvirtService::connectionChanged, Qt::QueuedConnection);
    connect(m_worker, &LibvirtWorker::domainStateChanged,
            this, &LibvirtService::domainStateChanged, Qt::QueuedConnection);
    connect(m_worker, &LibvirtWorker::operationFinished,
            this, &LibvirtService::operationFinished, Qt::QueuedConnection);
    connect(m_worker, &LibvirtWorker::importProgress,
            this, &LibvirtService::importProgress, Qt::QueuedConnection);
    connect(m_worker, &LibvirtWorker::domainCreated,
            this, &LibvirtService::domainCreated, Qt::QueuedConnection);
}

LibvirtService::~LibvirtService()
{
    stop();
}

void LibvirtService::start()
{
    if (!m_worker->isRunning())
        m_worker->start();
}

void LibvirtService::stop()
{
    m_worker->requestStop();
    if (m_worker->isRunning())
        m_worker->wait(5000);
}

bool LibvirtService::isConnected() const
{
    return m_worker->isConnected();
}

void LibvirtService::refresh()
{
    m_worker->post(LibvirtWorker::Refresh);
}

void LibvirtService::startDomain(const QString &name)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::Start, name));
}

void LibvirtService::shutdownDomain(const QString &name)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::Shutdown, name));
}

void LibvirtService::forceOffDomain(const QString &name)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::ForceOff, name));
}

void LibvirtService::pauseDomain(const QString &name)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::Pause, name));
}

void LibvirtService::resumeDomain(const QString &name)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::Resume, name));
}

void LibvirtService::rebootDomain(const QString &name)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::Reboot, name));
}

void LibvirtService::saveState(const QString &name)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::SaveState, name));
}

void LibvirtService::restoreState(const QString &name)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::RestoreState, name));
}

void LibvirtService::discardSavedState(const QString &name)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::DiscardSave, name));
}

void LibvirtService::renameDomain(const QString &oldName, const QString &newName)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::Rename, oldName, newName));
}

void LibvirtService::setNote(const QString &name, const QString &note)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::SetNote, name, note));
}

void LibvirtService::removeDomain(const QString &name, bool removeDisks)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::Remove, name, QString(), removeDisks));
}

void LibvirtService::sendKey(const QString &name, const QString &combo)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::SendKey, name, combo));
}

void LibvirtService::changeMedia(const QString &name, const QString &isoPath)
{
    m_worker->postWrite(request(LibvirtWorker::WriteRequest::ChangeMedia, name, isoPath));
}

void LibvirtService::startDomains(const QStringList &names)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::BatchStart;
    value.names = names;
    m_worker->postWrite(value);
}

void LibvirtService::shutdownDomains(const QStringList &names)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::BatchShutdown;
    value.names = names;
    m_worker->postWrite(value);
}

void LibvirtService::createDomain(const libvirtwrite::CreatePlan &plan)
{
    LibvirtWorker::WriteRequest value;
    value.type = LibvirtWorker::WriteRequest::CreateDomain;
    value.plan = plan;
    m_worker->postWrite(value);
}
