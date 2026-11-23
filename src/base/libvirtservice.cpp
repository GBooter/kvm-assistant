#include "libvirtservice.h"

#include "libvirtworker.h"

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
