#include "libvirtworker.h"

#include "base/libvirtreader.h"
#include "base/libvirtwriter.h"

#include <libvirt/virterror.h>

#include <QDateTime>
#include <QFileInfo>
#include <QVector>

#include <cerrno>
#include <climits>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

namespace {

constexpr char LIBVIRT_URI[] = "qemu:///system";
constexpr int TICK_MS = 3000;
constexpr int MAX_BACKOFF_SEC = 30;

// 关闭 libvirt 默认 stderr 打印：可选调用（如无备注的元数据）会输出无害错误，
// 错误仍可通过 virGetLastError 取到，不影响诊断。
void quietLibvirtError(void *, virErrorPtr)
{
}

} // namespace

LibvirtWorker *LibvirtWorker::s_eventOwner = nullptr;

LibvirtWorker::LibvirtWorker(QObject *parent)
    : QThread(parent)
{
    if (::pipe(m_wakeFds) == 0) {
        const int flags = ::fcntl(m_wakeFds[0], F_GETFL, 0);
        ::fcntl(m_wakeFds[0], F_SETFL, flags | O_NONBLOCK);
    }
}

LibvirtWorker::~LibvirtWorker()
{
    requestStop();
    if (isRunning())
        wait(5000);
    for (int &fd : m_wakeFds) {
        if (fd >= 0) {
            ::close(fd);
            fd = -1;
        }
    }
}

void LibvirtWorker::post(Command command)
{
    {
        QMutexLocker locker(&m_mutex);
        m_commands.enqueue(command);
    }
    wake();
}

void LibvirtWorker::postWrite(const WriteRequest &request)
{
    {
        QMutexLocker locker(&m_mutex);
        m_writes.enqueue(request);
    }
    wake();
}

void LibvirtWorker::postRead(const ReadRequest &request)
{
    {
        QMutexLocker locker(&m_mutex);
        m_reads.enqueue(request);
    }
    wake();
}

void LibvirtWorker::requestCancelCopy()
{
    m_cancelCopy.store(true);
    wake();
}

void LibvirtWorker::requestStop()
{
    m_stop.store(true);
    wake();
}

bool LibvirtWorker::isConnected() const
{
    return m_connected.load();
}

void LibvirtWorker::wake()
{
    if (m_wakeFds[1] >= 0) {
        const char byte = 'w';
        const ssize_t written = ::write(m_wakeFds[1], &byte, 1);
        Q_UNUSED(written);
    }
}

void LibvirtWorker::processCommands()
{
    QQueue<Command> commands;
    {
        QMutexLocker locker(&m_mutex);
        commands.swap(m_commands);
    }
    while (!commands.isEmpty()) {
        switch (commands.dequeue()) {
        case Shutdown:
            m_stop.store(true);
            return;
        case Refresh:
            refreshNow();
            break;
        }
    }

    QQueue<WriteRequest> writes;
    {
        QMutexLocker locker(&m_mutex);
        writes.swap(m_writes);
    }
    while (!writes.isEmpty() && !m_stop.load())
        executeWrite(writes.dequeue());

    QQueue<ReadRequest> reads;
    {
        QMutexLocker locker(&m_mutex);
        reads.swap(m_reads);
    }
    while (!reads.isEmpty() && !m_stop.load())
        executeRead(reads.dequeue());
}

void LibvirtWorker::executeRead(const ReadRequest &request)
{
    if (!m_conn || m_stopping) {
        emit readFailed(request.name, QStringLiteral("libvirt 连接不可用"));
        return;
    }

    QString error;
    switch (request.type) {
    case ReadRequest::Detail: {
        const libvirtdata::DomainDetail detail =
            libvirtdata::readDomainDetail(m_conn, request.name, &error);
        if (error.isEmpty())
            emit domainDetailReady(request.name, detail);
        else
            emit readFailed(request.name, error);
        break;
    }
    case ReadRequest::Snapshots: {
        const QVector<libvirtdata::SnapshotInfo> snapshots =
            libvirtdata::readSnapshots(m_conn, request.name, &error);
        if (error.isEmpty())
            emit snapshotsReady(request.name, snapshots);
        else
            emit readFailed(request.name, error);
        break;
    }
    case ReadRequest::Pools: {
        const QVector<libvirtdata::PoolDetail> pools = libvirtdata::readPools(m_conn, &error);
        if (error.isEmpty())
            emit poolsReady(pools);
        else
            emit readFailed(QStringLiteral("存储池"), error);
        break;
    }
    }
}

void LibvirtWorker::executeWrite(const WriteRequest &request)
{
    QString error;
    bool ok = false;
    QString message;

    const auto finish = [&](const QString &verb) {
        ok = true;
        message = QStringLiteral("%1：%2").arg(verb, request.name);
    };

    switch (request.type) {
    case WriteRequest::Start:
        ok = libvirtwrite::startDomain(request.name, &error);
        if (ok) finish(QStringLiteral("已启动"));
        break;
    case WriteRequest::Shutdown:
        ok = libvirtwrite::shutdownDomain(request.name, &error);
        if (ok) finish(QStringLiteral("已发送关机"));
        break;
    case WriteRequest::ForceOff:
        ok = libvirtwrite::forceOffDomain(request.name, &error);
        if (ok) finish(QStringLiteral("已强制关机"));
        break;
    case WriteRequest::ForceReboot:
        ok = libvirtwrite::forceRebootDomain(request.name, &error);
        if (ok) finish(QStringLiteral("已强制重启"));
        break;
    case WriteRequest::Pause:
        ok = libvirtwrite::pauseDomain(request.name, &error);
        if (ok) finish(QStringLiteral("已暂停"));
        break;
    case WriteRequest::Resume:
        ok = libvirtwrite::resumeDomain(request.name, &error);
        if (ok) finish(QStringLiteral("已恢复运行"));
        break;
    case WriteRequest::Reboot:
        ok = libvirtwrite::rebootDomain(request.name, &error);
        if (ok) finish(QStringLiteral("已发送重启"));
        break;
    case WriteRequest::SaveState:
        ok = libvirtwrite::saveState(request.name, &error);
        if (ok) finish(QStringLiteral("已保存状态"));
        break;
    case WriteRequest::RestoreState:
        ok = libvirtwrite::restoreState(request.name, &error);
        if (ok) finish(QStringLiteral("已恢复状态"));
        break;
    case WriteRequest::DiscardSave:
        ok = libvirtwrite::discardSavedState(request.name, &error);
        if (ok) finish(QStringLiteral("已放弃保存状态"));
        break;
    case WriteRequest::Rename:
        ok = libvirtwrite::renameDomain(request.name, request.arg, &error);
        if (ok) {
            message = QStringLiteral("已重命名：%1 → %2").arg(request.name, request.arg);
            emit domainRenamed(request.name, request.arg);
        }
        break;
    case WriteRequest::SetNote:
        ok = libvirtwrite::setNote(request.name, request.arg, &error);
        if (ok) finish(QStringLiteral("已保存备注"));
        break;
    case WriteRequest::Remove:
        ok = libvirtwrite::removeDomain(request.name, request.flag, &error);
        if (ok) finish(QStringLiteral("已删除"));
        break;
    case WriteRequest::SendKey:
        ok = libvirtwrite::sendKey(request.name, request.arg, &error);
        if (ok) finish(QStringLiteral("已发送按键"));
        break;
    case WriteRequest::ChangeMedia:
        ok = libvirtwrite::changeMedia(request.name, request.arg, &error);
        if (ok) finish(QStringLiteral("已更换安装介质"));
        break;
    case WriteRequest::SnapshotCreate:
        ok = libvirtwrite::createSnapshot(request.name, request.arg, request.description,
                                          request.includeMemory, &error);
        if (ok)
            message = QStringLiteral("已创建快照：%1").arg(request.arg);
        break;
    case WriteRequest::SnapshotRevert:
        ok = libvirtwrite::revertSnapshot(request.name, request.arg, &error);
        if (ok)
            message = QStringLiteral("已回滚到快照：%1").arg(request.arg);
        break;
    case WriteRequest::SnapshotDelete:
        ok = libvirtwrite::deleteSnapshot(request.name, request.arg, request.flag, &error);
        if (ok)
            message = QStringLiteral("已删除快照：%1").arg(request.arg);
        break;
    case WriteRequest::PoolCreate:
        ok = libvirtwrite::defineDirectoryPool(request.name, request.arg, &error);
        if (ok)
            finish(QStringLiteral("已创建存储池"));
        break;
    case WriteRequest::PoolDelete:
        ok = libvirtwrite::deletePool(request.name, request.flag, &error);
        if (ok)
            finish(QStringLiteral("已删除存储池"));
        break;
    case WriteRequest::PoolEnsureRunning:
        ok = libvirtwrite::ensurePoolRunningAutostart(request.name, &error);
        if (ok)
            finish(QStringLiteral("存储池已启动并设为开机自启"));
        break;
    case WriteRequest::ResizeDisk:
        ok = libvirtwrite::resizeDisk(request.name, request.arg, request.value, &error);
        if (ok)
            message = QStringLiteral("已扩容：%1 → %2 GiB")
                          .arg(request.arg)
                          .arg(request.value / (1024LL * 1024 * 1024));
        break;
    case WriteRequest::MigrateDisks: {
        m_cancelCopy.store(false);
        const auto progress = [this](int percent, const QString &progressMessage) {
            emit importProgress(percent, progressMessage);
        };
        const auto cancelled = [this] { return m_cancelCopy.load(); };
        ok = libvirtwrite::migrateDisks(request.name, request.description, request.flag,
                                        progress, cancelled, &error);
        if (ok)
            message = QStringLiteral("已迁移到存储池：%1").arg(request.description);
        break;
    }
    case WriteRequest::CloneDomain: {
        m_cancelCopy.store(false);
        const auto progress = [this](int percent, const QString &progressMessage) {
            emit importProgress(percent, progressMessage);
        };
        const auto cancelled = [this] { return m_cancelCopy.load(); };
        ok = libvirtwrite::cloneDomain(request.name, request.arg, request.description,
                                       progress, cancelled, &error);
        if (ok)
            message = QStringLiteral("已克隆：%1").arg(request.arg);
        break;
    }
    case WriteRequest::CloneLinked: {
        m_cancelCopy.store(false);
        const auto progress = [this](int percent, const QString &progressMessage) {
            emit importProgress(percent, progressMessage);
        };
        const auto cancelled = [this] { return m_cancelCopy.load(); };
        ok = libvirtwrite::cloneDomainLinked(request.name, request.arg, request.description,
                                             progress, cancelled, &error);
        if (ok)
            message = QStringLiteral("已创建链接克隆：%1").arg(request.arg);
        break;
    }
    case WriteRequest::SetCompute: {
        bool restartPending = false;
        ok = libvirtwrite::applyComputeConfig(request.name, request.vcpu, request.memoryMiB,
                                              request.reboot, &error, &restartPending);
        if (ok && restartPending) {
            // 已将 ACPI 关机交给 guest；后续等待/开机由 tick 异步推进，避免阻塞 worker。
            m_pendingComputeRestart.active = true;
            m_pendingComputeRestart.domainName = request.name;
            m_pendingComputeRestart.deadlineMs = QDateTime::currentMSecsSinceEpoch() + 40000;
            return;
        }
        if (ok)
            message = request.reboot
                ? QStringLiteral("已保存计算配置并重启")
                : QStringLiteral("已保存计算配置（重启后生效）");
        break;
    }
    case WriteRequest::SetAutostart:
        ok = libvirtwrite::setAutostart(request.name, request.flag, &error);
        if (ok)
            message = request.flag ? QStringLiteral("已开启开机自启")
                                   : QStringLiteral("已关闭开机自启");
        break;
    case WriteRequest::SetBootOrder:
        ok = libvirtwrite::setBootOrder(request.name, request.bootOrder, &error);
        if (ok)
            message = QStringLiteral("已保存引导顺序（重启后生效）");
        break;
    case WriteRequest::AddNic: {
        QString note;
        ok = libvirtwrite::addNic(request.name, request.arg, request.mac,
                                  request.description, &error, &note);
        if (ok)
            message = note.isEmpty() ? QStringLiteral("已添加网卡") : note;
        break;
    }
    case WriteRequest::RemoveNic:
        ok = libvirtwrite::removeNic(request.name, request.arg, &error);
        if (ok)
            message = QStringLiteral("已移除网卡");
        break;
    case WriteRequest::SetNicNetwork: {
        QString note;
        ok = libvirtwrite::setNicNetwork(request.name, request.mac, request.description,
                                         &error, &note);
        if (ok)
            message = note.isEmpty() ? QStringLiteral("已切换网卡连接方式") : note;
        break;
    }
    case WriteRequest::ImportIso: {
        m_cancelCopy.store(false);
        const auto progress = [this](int percent, const QString &progressMessage) {
            emit importProgress(percent, progressMessage);
        };
        const auto cancelled = [this] { return m_cancelCopy.load(); };
        QString importedPath;
        ok = libvirtwrite::importIsoToPool(request.name, request.arg, progress, cancelled,
                                           &importedPath, &error);
        if (ok)
            message = QStringLiteral("已导入 ISO：%1").arg(QFileInfo(request.arg).fileName());
        emit isoImported(ok, request.arg, importedPath);
        break;
    }
    case WriteRequest::DeleteIso:
        ok = libvirtwrite::deleteIsoVolume(request.name, request.arg, &error);
        if (ok)
            message = QStringLiteral("已删除 ISO 卷：%1").arg(request.arg);
        break;
    case WriteRequest::SetVideo:
        ok = libvirtwrite::setVideoModel(request.name, request.arg, &error);
        if (ok)
            message = QStringLiteral("已保存显卡型号（重启后生效）");
        break;
    case WriteRequest::AddDisk:
        ok = libvirtwrite::addDisk(request.name, request.arg, request.sizeGiB, &error);
        if (ok)
            message = QStringLiteral("已添加磁盘（%1 GiB）").arg(request.sizeGiB);
        break;
    case WriteRequest::RemoveDisk:
        ok = libvirtwrite::removeDisk(request.name, request.arg, request.flag, &error);
        if (ok)
            message = QStringLiteral("已移除磁盘：%1").arg(request.arg);
        break;
    case WriteRequest::EjectMedia:
        ok = libvirtwrite::ejectMedia(request.name, &error);
        if (ok)
            message = QStringLiteral("已弹出光驱");
        break;
    case WriteRequest::ProbeSnapshot:
        ok = libvirtwrite::probeSnapshot(request.name, &error);
        message = ok ? QStringLiteral("快照能力探测通过") : error;
        break;
    case WriteRequest::ConnectNat: {
        QString note;
        ok = libvirtwrite::connectNat(request.name, &error, &note);
        if (ok) {
            message = note.isEmpty() ? QStringLiteral("已接入 NAT（default 网络）") : note;
        }
        break;
    }
    case WriteRequest::ConnectHostOnly: {
        QString note;
        ok = libvirtwrite::connectHostOnly(request.name, &error, &note);
        if (ok) {
            message = note.isEmpty()
                          ? QStringLiteral("已接入仅主机网络（hostonly0，不能上外网）")
                          : note;
        }
        break;
    }
    case WriteRequest::EnsureDefaultNetwork: {
        QString note;
        ok = libvirtwrite::ensureDefaultNetwork(&error, &note);
        if (ok)
            message = note.isEmpty() ? QStringLiteral("默认网络已就绪") : note;
        break;
    }
    case WriteRequest::EnsureHostOnlyNetwork: {
        QString note;
        ok = libvirtwrite::ensureHostOnlyNetwork(&error, &note);
        if (ok)
            message = note.isEmpty() ? QStringLiteral("仅主机网络已就绪") : note;
        break;
    }
    case WriteRequest::EnsureDefaultPool:
        ok = libvirtwrite::ensureDefaultPool(&error);
        if (ok)
            message = QStringLiteral("默认存储池已就绪");
        break;
    case WriteRequest::CreatePrivateNetwork: {
        QString note;
        ok = libvirtwrite::createPrivateNetwork(request.name, request.arg, &error, &note);
        if (ok)
            message = note.isEmpty() ? QStringLiteral("已创建私有网络：%1").arg(request.name) : note;
        break;
    }
    case WriteRequest::UpdateNetworkSubnet: {
        QString note;
        ok = libvirtwrite::updateNetworkSubnet(request.name, request.arg, &error, &note);
        if (ok)
            message = note.isEmpty() ? QStringLiteral("网络「%1」网段已更新").arg(request.name) : note;
        break;
    }
    case WriteRequest::DeleteNetwork: {
        QString note;
        ok = libvirtwrite::deleteNetwork(request.name, &error, &note);
        if (ok)
            message = note.isEmpty() ? QStringLiteral("已删除私有网络：%1").arg(request.name) : note;
        break;
    }
    case WriteRequest::ExportDisks: {
        m_cancelCopy.store(false);
        const auto progress = [this](int percent, const QString &progressMessage) {
            emit importProgress(percent, progressMessage);
        };
        const auto cancelled = [this] { return m_cancelCopy.load(); };
        ok = libvirtwrite::exportDomainDisks(request.name, request.arg, progress, cancelled,
                                             &error);
        if (ok)
            message = QStringLiteral("已导出到：%1").arg(request.arg);
        break;
    }
    case WriteRequest::ImportBackup: {
        m_cancelCopy.store(false);
        const auto progress = [this](int percent, const QString &progressMessage) {
            emit importProgress(percent, progressMessage);
        };
        const auto cancelled = [this] { return m_cancelCopy.load(); };
        ok = libvirtwrite::importDomainBackup(request.arg, request.name, request.description,
                                              progress, cancelled, &error);
        if (ok)
            message = QStringLiteral("已导入恢复：%1").arg(request.name);
        break;
    }
    case WriteRequest::CreateDomain: {
        const auto progress = [this](int percent, const QString &progressMessage) {
            emit importProgress(percent, progressMessage);
        };
        const libvirtwrite::CreateResult created =
            libvirtwrite::createDomain(request.plan, progress);
        ok = created.ok;
        message = created.ok
            ? QStringLiteral("已创建：%1").arg(created.domainName)
            : created.error;
        emit domainCreated(created.ok, message, created.domainName);
        break;
    }
    case WriteRequest::BatchStart:
    case WriteRequest::BatchShutdown: {
        const bool start = request.type == WriteRequest::BatchStart;
        int succeeded = 0;
        QStringList failures;
        for (const QString &name : request.names) {
            QString oneError;
            const bool one = start ? libvirtwrite::startDomain(name, &oneError)
                                   : libvirtwrite::shutdownDomain(name, &oneError);
            if (one)
                ++succeeded;
            else
                failures << QStringLiteral("%1：%2").arg(name, oneError);
        }
        ok = failures.isEmpty();
        message = QStringLiteral("已%1 %2 台")
                      .arg(start ? QStringLiteral("启动") : QStringLiteral("发送关机"),
                           QString::number(succeeded));
        if (!failures.isEmpty())
            message += QStringLiteral("；失败 %1 台：%2")
                           .arg(QString::number(failures.size()), failures.join(QStringLiteral("；")));
        break;
    }
    }

    if (!ok && message.isEmpty())
        message = error.isEmpty() ? QStringLiteral("操作失败") : error;

    emit operationFinished(ok, message);
    refreshNow();
}

// ---- 自实现 libvirt 事件循环 ----

void LibvirtWorker::registerEventImpl()
{
    s_eventOwner = this;
    static bool registered = false;
    if (!registered) {
        virEventRegisterImpl(addHandleImpl, updateHandleImpl, removeHandleImpl,
                             addTimeoutImpl, updateTimeoutImpl, removeTimeoutImpl);
        registered = true;
    }
}

int LibvirtWorker::addHandleImpl(int fd, int events, virEventHandleCallback cb,
                                 void *opaque, virFreeCallback ff)
{
    if (!s_eventOwner)
        return -1;
    Handle handle;
    handle.fd = fd;
    handle.events = events;
    handle.cb = cb;
    handle.opaque = opaque;
    handle.ff = ff;
    const int id = s_eventOwner->m_nextHandle++;
    s_eventOwner->m_handles.insert(id, handle);
    s_eventOwner->wake();
    return id;
}

void LibvirtWorker::updateHandleImpl(int watch, int events)
{
    if (!s_eventOwner)
        return;
    auto it = s_eventOwner->m_handles.find(watch);
    if (it == s_eventOwner->m_handles.end())
        return;
    it->events = events;
    s_eventOwner->wake();
}

int LibvirtWorker::removeHandleImpl(int watch)
{
    if (!s_eventOwner)
        return -1;
    auto it = s_eventOwner->m_handles.find(watch);
    if (it == s_eventOwner->m_handles.end())
        return -1;
    const Handle handle = it.value();
    s_eventOwner->m_handles.erase(it);
    // 不同步调用 ff：libvirt 可能在持有 socket 对象锁时移除 watch，
    // ff 内的 virObjectUnref 会重入同一把非递归锁而自锁。
    if (handle.ff)
        s_eventOwner->m_pendingFrees.append({handle.ff, handle.opaque});
    s_eventOwner->wake();
    return 0;
}

int LibvirtWorker::addTimeoutImpl(int interval, virEventTimeoutCallback cb,
                                  void *opaque, virFreeCallback ff)
{
    if (!s_eventOwner)
        return -1;
    Timer timer;
    timer.interval = interval;
    timer.next = QDateTime::currentMSecsSinceEpoch() + qMax(0, interval);
    timer.cb = cb;
    timer.opaque = opaque;
    timer.ff = ff;
    const int id = s_eventOwner->m_nextTimer++;
    s_eventOwner->m_timers.insert(id, timer);
    s_eventOwner->wake();
    return id;
}

void LibvirtWorker::updateTimeoutImpl(int timer, int interval)
{
    if (!s_eventOwner)
        return;
    auto it = s_eventOwner->m_timers.find(timer);
    if (it == s_eventOwner->m_timers.end())
        return;
    it->interval = interval;
    it->next = QDateTime::currentMSecsSinceEpoch() + qMax(0, interval);
    s_eventOwner->wake();
}

int LibvirtWorker::removeTimeoutImpl(int timer)
{
    if (!s_eventOwner)
        return -1;
    auto it = s_eventOwner->m_timers.find(timer);
    if (it == s_eventOwner->m_timers.end())
        return -1;
    const Timer value = it.value();
    s_eventOwner->m_timers.erase(it);
    if (value.ff)
        s_eventOwner->m_pendingFrees.append({value.ff, value.opaque});
    s_eventOwner->wake();
    return 0;
}

int LibvirtWorker::computeTimeoutMs() const
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    qint64 nearest = -1;
    for (const Timer &timer : m_timers) {
        if (timer.interval < 0)
            continue;
        const qint64 delta = timer.next - now;
        if (nearest < 0 || delta < nearest)
            nearest = delta;
    }
    if (nearest < 0)
        return -1;
    return int(qBound<qint64>(qint64(0), nearest, qint64(INT_MAX)));
}

void LibvirtWorker::dispatchTimers()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QVector<int> expired;
    for (auto it = m_timers.cbegin(); it != m_timers.cend(); ++it) {
        if (it->interval >= 0 && it->next <= now)
            expired << it.key();
    }

    for (int id : expired) {
        auto it = m_timers.find(id);
        if (it == m_timers.end())
            continue;
        const Timer timer = it.value();
        if (timer.interval > 0) {
            it->next = now + timer.interval;
        } else if (timer.interval == 0) {
            it->next = now + 1;   // 避免 0 间隔忙等
        } else {
            m_timers.erase(it);
        }
        if (timer.cb)
            timer.cb(id, timer.opaque);
    }
}

void LibvirtWorker::drainPendingFrees()
{
    // 此时调用栈上已无 libvirt 的锁，ff 内的 unref/dispose 不会重入。
    // 限定轮数，避免 ff 内反复注册/注销导致本函数不返回。
    for (int round = 0; round < 8 && !m_pendingFrees.isEmpty(); ++round) {
        const QVector<PendingFree> frees = m_pendingFrees;
        m_pendingFrees.clear();
        for (const PendingFree &pending : frees) {
            if (pending.ff)
                pending.ff(pending.opaque);
        }
    }
}

void LibvirtWorker::runOnce()
{
    drainPendingFrees();

    QVector<pollfd> fds;
    QVector<int> watchIds;

    // 0 号固定为命令唤醒管道
    pollfd commandFd;
    commandFd.fd = m_wakeFds[0];
    commandFd.events = POLLIN;
    commandFd.revents = 0;
    fds << commandFd;
    watchIds << -1;

    for (auto it = m_handles.cbegin(); it != m_handles.cend(); ++it) {
        pollfd pfd;
        pfd.fd = it->fd;
        pfd.events = 0;
        if (it->events & VIR_EVENT_HANDLE_READABLE)
            pfd.events |= POLLIN;
        if (it->events & VIR_EVENT_HANDLE_WRITABLE)
            pfd.events |= POLLOUT;
        pfd.revents = 0;
        fds << pfd;
        watchIds << it.key();
    }

    const int timeout = computeTimeoutMs();
    const int rc = ::poll(fds.data(), nfds_t(fds.size()), timeout);
    if (rc < 0) {
        if (errno == EINTR)
            return;
        QThread::msleep(20);
        return;
    }

    if (fds.at(0).revents & POLLIN) {
        char buffer[64];
        while (::read(m_wakeFds[0], buffer, sizeof(buffer)) > 0) {
            // 排空唤醒字节
        }
        processCommands();
        if (m_stop.load())
            return;
    }

    for (int i = 1; i < fds.size(); ++i) {
        if (fds.at(i).revents == 0)
            continue;
        auto it = m_handles.find(watchIds.at(i));
        if (it == m_handles.end())
            continue;

        int events = 0;
        if (fds.at(i).revents & POLLIN)
            events |= VIR_EVENT_HANDLE_READABLE;
        if (fds.at(i).revents & POLLOUT)
            events |= VIR_EVENT_HANDLE_WRITABLE;
        if (fds.at(i).revents & POLLERR)
            events |= VIR_EVENT_HANDLE_ERROR;
        if (fds.at(i).revents & POLLHUP)
            events |= VIR_EVENT_HANDLE_HANGUP;

        const Handle handle = it.value();
        if (handle.cb)
            handle.cb(watchIds.at(i), handle.fd, events, handle.opaque);
    }

    dispatchTimers();
}

void LibvirtWorker::run()
{
    virSetErrorFunc(nullptr, quietLibvirtError);
    registerEventImpl();
    virInitialize();

    const int tickHandle = addTimeoutImpl(TICK_MS, tickCallback, this, nullptr);
    openConnection();

    while (!m_stop.load())
        runOnce();

    m_stopping = true;
    if (tickHandle >= 0)
        removeTimeoutImpl(tickHandle);
    closeConnection(true);
    drainPendingFrees();

    // libvirt 在 close 时已移除自己的 handle；清掉残留防御。
    m_handles.clear();
    m_timers.clear();
    s_eventOwner = nullptr;
}

void LibvirtWorker::openConnection()
{
    if (m_stopping || m_stop.load())
        return;

    virResetLastError();
    virConnectPtr conn = virConnectOpenReadOnly(LIBVIRT_URI);
    if (!conn) {
        const virErrorPtr err = virGetLastError();
        const QString detail = (err && err->message) ? QString::fromUtf8(err->message) : QString();
        const auto problem = libvirtdata::classifyOpenError(detail);
        emit connectionChanged(false, libvirtdata::connectionMessage(problem, detail));

        m_connected.store(false);
        m_nextRetryMs = QDateTime::currentMSecsSinceEpoch() + qint64(m_backoffSec) * 1000;
        m_backoffSec = qMin(m_backoffSec * 2, MAX_BACKOFF_SEC);
        return;
    }

    m_conn = conn;
    virConnectRegisterCloseCallback(conn, closeCallback, this, nullptr);
    virConnectSetKeepAlive(conn, 30, 3);
    virConnectDomainEventRegisterAny(conn, nullptr, VIR_DOMAIN_EVENT_ID_LIFECYCLE,
                                     VIR_DOMAIN_EVENT_CALLBACK(lifecycleCallback), this, nullptr);
    virResetLastError();

    m_connected.store(true);
    m_backoffSec = 1;
    emit connectionChanged(true, QString());
    refreshNow();
}

void LibvirtWorker::refreshNow()
{
    if (!m_conn || m_stopping)
        return;

    QString error;
    const libvirtdata::Snapshot snapshot = libvirtdata::readSnapshot(m_conn, &error);
    if (!error.isEmpty()) {
        emit connectionChanged(false, error);
        return;
    }
    // 内容未变化时不发信号：3s tick 仍能维持“连接正常”巡检，但不触发 UI 全量重建。
    if (m_hasLastSnapshot && libvirtdata::sameSnapshot(m_lastSnapshot, snapshot))
        return;
    m_lastSnapshot = snapshot;
    m_hasLastSnapshot = true;
    emit snapshotReady(snapshot);
}

void LibvirtWorker::pollPendingComputeRestart()
{
    if (!m_pendingComputeRestart.active || m_stopping)
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (!m_conn) {
        if (now >= m_pendingComputeRestart.deadlineMs) {
            finishPendingComputeRestart(
                false, QStringLiteral("配置已保存，但虚拟机未在 40 秒内关机；"
                                      "请手动关闭后再开机生效"));
        }
        return;
    }

    const QString name = m_pendingComputeRestart.domainName;
    bool stillRunning = true;
    QString error;
    if (!libvirtwrite::checkComputeRestart(name, &stillRunning, &error)) {
        finishPendingComputeRestart(false,
                                    error.isEmpty() ? QStringLiteral("重启虚拟机失败") : error);
        return;
    }
    if (!stillRunning) {
        finishPendingComputeRestart(true, QStringLiteral("已保存计算配置并重启：%1").arg(name));
        return;
    }
    if (now >= m_pendingComputeRestart.deadlineMs) {
        finishPendingComputeRestart(false, QStringLiteral("配置已保存，但虚拟机未在 40 秒内关机；"
                                                          "请手动关闭后再开机生效"));
    }
}

void LibvirtWorker::finishPendingComputeRestart(bool ok, const QString &message)
{
    m_pendingComputeRestart = PendingComputeRestart();
    emit operationFinished(ok, message);
    refreshNow();
}

void LibvirtWorker::closeConnection(bool intentional)
{
    if (!m_conn)
        return;
    virConnectPtr conn = m_conn;
    m_conn = nullptr;
    m_connected.store(false);
    m_hasLastSnapshot = false;
    if (intentional)
        m_stopping = true;
    virConnectClose(conn);
}

void LibvirtWorker::tickCallback(int, void *opaque)
{
    auto *self = static_cast<LibvirtWorker *>(opaque);
    if (self->m_stopping || self->m_stop.load())
        return;

    self->processCommands();

    if (!self->m_conn) {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now >= self->m_nextRetryMs)
            self->openConnection();
    } else {
        self->refreshNow();
    }
    self->pollPendingComputeRestart();
}

void LibvirtWorker::closeCallback(virConnectPtr, int, void *opaque)
{
    auto *self = static_cast<LibvirtWorker *>(opaque);
    if (self->m_stopping)
        return;

    // 连接已由 libvirt 关闭，不能再 virConnectClose。
    self->m_conn = nullptr;
    self->m_connected.store(false);
    self->m_nextRetryMs = QDateTime::currentMSecsSinceEpoch() + qint64(self->m_backoffSec) * 1000;
    self->m_backoffSec = qMin(self->m_backoffSec * 2, MAX_BACKOFF_SEC);
    emit self->connectionChanged(false, QStringLiteral("libvirt 连接已断开，正在重连"));
}

void LibvirtWorker::lifecycleCallback(virConnectPtr, virDomainPtr domain,
                                      int, int, void *opaque)
{
    auto *self = static_cast<LibvirtWorker *>(opaque);
    if (!domain)
        return;

    virDomainInfo info;
    if (virDomainGetInfo(domain, &info) < 0) {
        virResetLastError();
        return;
    }
    const char *name = virDomainGetName(domain);
    if (!name)
        return;

    emit self->domainStateChanged(QString::fromUtf8(name),
                                  int(libvirtdata::stateFromLibvirt(info.state)));
    // 下一轮事件循环立即刷新列表。
    self->post(Refresh);
}
