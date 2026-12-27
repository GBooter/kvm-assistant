#include "systemfiledialog.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QTimer>
#include <QUrl>

namespace {

const QString kDefaultService = QStringLiteral("com.deepin.filemanager.filedialog");
const QString kManagerPath = QStringLiteral("/com/deepin/filemanager/filedialogmanager");
const QString kManagerIface = QStringLiteral("com.deepin.filemanager.filedialogmanager");
const QString kDialogIface = QStringLiteral("com.deepin.filemanager.filedialog");

// 与 QFileDialog::FileMode / AcceptMode / ViewMode 枚举值一致，dde-file-dialog 直接透传使用。
constexpr int kFileModeExistingFile = 1;
constexpr int kFileModeDirectory = 2;
constexpr int kAcceptModeOpen = 0;
constexpr int kViewModeDetail = 0;

// QDir::Filter 组合（dde-file-dialog 的 filter 属性取值，与平台主题帮手一致）：
// 文件模式 = AllEntries|System|NoDotAndDotDot；目录模式不含 Files。
constexpr int kFilterFile =
    QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot;
constexpr int kFilterDirectory =
    QDir::Dirs | QDir::Drives | QDir::System | QDir::NoDotAndDotDot;

// QFileDialog::Option：目录模式 ShowDirsOnly（隐藏文件条目；文件模式为 0）。
constexpr int kOptionsDirectoryOnly = 0x00000001;

} // namespace

SystemFileDialog::SystemFileDialog(QObject *parent)
    : QObject(parent)
    , m_serviceName(kDefaultService)
{
}

SystemFileDialog::~SystemFileDialog()
{
    cleanup(false);
}

void SystemFileDialog::setServiceName(const QString &serviceName)
{
    const QString next = serviceName.trimmed();
    m_serviceName = next.isEmpty() ? kDefaultService : next;
}

void SystemFileDialog::cleanup(bool notify)
{
    if (m_heartbeat) {
        m_heartbeat->stop();
        delete m_heartbeat;
        m_heartbeat = nullptr;
    }

    const bool wasBusy = m_busy;
    m_busy = false;

    if (!m_dialogPath.isEmpty()) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.disconnect(m_serviceName, m_dialogPath, kDialogIface,
                       QStringLiteral("accepted"), this, SLOT(onAccepted()));
        bus.disconnect(m_serviceName, m_dialogPath, kDialogIface,
                       QStringLiteral("rejected"), this, SLOT(onRejected()));
        bus.disconnect(m_serviceName, m_dialogPath, kDialogIface,
                       QStringLiteral("destroyed"), this, SLOT(onServiceDestroyed()));
        // 异步通知服务端释放对象，避免对话框关闭/应用退出路径被 D-Bus 同步等待阻塞。
        const QDBusMessage releaseDialog = QDBusMessage::createMethodCall(
            m_serviceName, m_dialogPath, kDialogIface, QStringLiteral("deleteLater"));
        bus.asyncCall(releaseDialog);
        if (m_manager) {
            QDBusMessage destroy = QDBusMessage::createMethodCall(
                m_serviceName, kManagerPath, kManagerIface, QStringLiteral("destroyDialog"));
            destroy << QVariant::fromValue(QDBusObjectPath(m_dialogPath));
            bus.asyncCall(destroy);
        }
        m_dialogPath.clear();
    }

    delete m_dialog;
    m_dialog = nullptr;
    delete m_manager;
    m_manager = nullptr;

    if (wasBusy && notify)
        emit busyChanged();
}

QString SystemFileDialog::errorOf(const QDBusInterface *iface, const QString &fallback)
{
    if (iface && iface->lastError().isValid()) {
        const QString detail = iface->lastError().message();
        if (!detail.isEmpty())
            return fallback + QStringLiteral("（%1）").arg(detail);
    }
    return fallback;
}

void SystemFileDialog::fail(const QString &message)
{
    cleanup();
    emit failed(message);
}

bool SystemFileDialog::callOk(const QString &method, const QVariant &arg, QString *error)
{
    if (!m_dialog) {
        if (error)
            *error = tr("系统文件管理器不可用。");
        return false;
    }
    const QDBusMessage reply = m_dialog->call(method, arg);
    if (reply.type() != QDBusMessage::ReplyMessage) {
        if (error) {
            const QString detail = reply.errorMessage().isEmpty()
                                       ? reply.errorName() : reply.errorMessage();
            *error = tr("无法调用 deepin 文件管理器：%1").arg(detail);
        }
        return false;
    }
    return true;
}

void SystemFileDialog::startHeartbeat()
{
    if (!m_dialog || m_heartbeat)
        return;
    const int interval = m_dialog->property("heartbeatInterval").toInt();
    if (interval <= 0)
        return;
    const int ms = qMax(1000, qMin(int(interval / 1.5), interval - 5000));
    if (ms <= 0)
        return;
    m_heartbeat = new QTimer(this);
    m_heartbeat->setInterval(ms);
    connect(m_heartbeat, &QTimer::timeout, this, &SystemFileDialog::onHeartbeat);
    m_heartbeat->start();
}

void SystemFileDialog::onHeartbeat()
{
    if (!m_busy || !m_dialog)
        return;
    const QDBusMessage reply = m_dialog->call(QStringLiteral("makeHeartbeat"));
    if (reply.type() == QDBusMessage::ErrorMessage) {
        // 旧版服务没有心跳接口：停掉定时器即可，不影响文件对话框本身。
        if (m_heartbeat)
            m_heartbeat->stop();
    }
}

bool SystemFileDialog::open(const QString &title, const QString &startDir,
                            const QStringList &nameFilters, const QString &selectedPath)
{
    return beginOpen(title, startDir, selectedPath, Mode::ExistingFile, nameFilters);
}

bool SystemFileDialog::openDirectory(const QString &title, const QString &startDir,
                                     const QString &selectedPath)
{
    return beginOpen(title, startDir, selectedPath, Mode::Directory, QStringList());
}

bool SystemFileDialog::beginOpen(const QString &title, const QString &startDir,
                                 const QString &selectedPath, Mode mode,
                                 const QStringList &nameFilters)
{
    if (m_busy)
        return false;

    cleanup(false);
    m_mode = mode;
    m_nameFilters = nameFilters;
    m_pendingSelectedPath = selectedPath;

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        const QString msg = tr("无法连接系统会话总线，不能打开 deepin 文件管理器。");
        emit failed(msg);
        return false;
    }

    m_manager = new QDBusInterface(m_serviceName, kManagerPath, kManagerIface, bus, this);
    if (!m_manager->isValid()) {
        const QString msg = tr("无法打开 deepin 文件管理器，请确认系统文件选择器服务可用。");
        const QString detail = m_manager->lastError().message();
        const QString finalMsg = detail.isEmpty() ? msg : msg + QStringLiteral("（%1）").arg(detail);
        fail(finalMsg);
        return false;
    }

    // createDialog 的 key 参数为保留扩展位，Deepin 平台主题同样传空串。
    const QDBusMessage createReply = m_manager->call(QStringLiteral("createDialog"), QString());
    const QDBusReply<QDBusObjectPath> created(createReply);
    const QString path = created.isValid() ? created.value().path() : QString();
    if (path.isEmpty()) {
        const QString msg = tr("无法打开 deepin 文件管理器，请确认系统文件选择器服务可用。");
        const QString detail = createReply.errorMessage().isEmpty()
                                   ? createReply.errorName() : createReply.errorMessage();
        fail(detail.isEmpty() ? msg : msg + QStringLiteral("（%1）").arg(detail));
        return false;
    }
    m_dialogPath = path;

    m_dialog = new QDBusInterface(m_serviceName, m_dialogPath, kDialogIface, bus, this);
    if (!m_dialog->isValid()) {
        const QString msg = tr("系统文件管理器对话框创建失败。");
        fail(errorOf(m_dialog, msg));
        return false;
    }

    // 信号先接线再交互，避免对话框即时返回时丢失 accepted/rejected。
    bus.connect(m_serviceName, m_dialogPath, kDialogIface,
                QStringLiteral("accepted"), this, SLOT(onAccepted()));
    bus.connect(m_serviceName, m_dialogPath, kDialogIface,
                QStringLiteral("rejected"), this, SLOT(onRejected()));
    bus.connect(m_serviceName, m_dialogPath, kDialogIface,
                QStringLiteral("destroyed"), this, SLOT(onServiceDestroyed()));

    m_busy = true;
    emit busyChanged();

    // 关键顺序（deepin 25 / DFM 6.6.7 实测，与平台主题 QDeepinFileDialogHelper 一致）：
    // 全部模式参数必须紧跟 createDialog、在 show 之前一次性下发；
    // show 之后再调用（含 setLabelText/重申模式/切目录）都会丢掉底部「取消 / 打开」操作栏。
    QString dir = startDir.trimmed();
    if (dir.isEmpty() || !QFileInfo(dir).isDir())
        dir = QDir::homePath();

    // 1) QDir::Filter 组合（决定文件视图条目类型）
    m_dialog->setProperty("filter",
                          mode == Mode::Directory ? kFilterDirectory : kFilterFile);
    // 2) 目录模式 ShowDirsOnly；文件模式 0
    m_dialog->call(QStringLiteral("setOptions"),
                   mode == Mode::Directory ? kOptionsDirectoryOnly : 0);
    // 3) 标题（目录模式默认文案）
    callOk(QStringLiteral("setWindowTitle"),
           title.trimmed().isEmpty()
               ? (mode == Mode::Directory ? tr("选择目录") : tr("选择 ISO 镜像"))
               : title.trimmed(),
           nullptr);
    // 4) 视图（详细列表）
    m_dialog->setProperty("viewMode", kViewModeDetail);
    // 5) 文件模式
    m_dialog->call(QStringLiteral("setFileMode"),
                   mode == Mode::Directory ? kFileModeDirectory : kFileModeExistingFile);
    // 6) 接受模式（打开）
    m_dialog->setProperty("acceptMode", kAcceptModeOpen);
    // 7) 文件模式：名称过滤器（目录模式不设置，状态栏自动隐藏「格式」下拉）
    if (mode == Mode::ExistingFile) {
        QStringList filters = m_nameFilters;
        filters.removeAll(QString());
        if (filters.isEmpty())
            filters << QStringLiteral("ISO 镜像 (*.iso)");
        m_dialog->setProperty("nameFilters", filters);
    }
    // 8) 起始目录（必须在 show 之前；show 后再切目录会丢操作栏且不导航）
    m_dialog->setProperty("directoryUrl",
                          QUrl::fromLocalFile(dir).toString(QUrl::FullyEncoded));
    // 9) 文件模式：预选已存在文件
    if (mode == Mode::ExistingFile && !m_pendingSelectedPath.isEmpty()
        && QFileInfo(m_pendingSelectedPath).isFile()) {
        m_dialog->call(QStringLiteral("selectUrl"),
                       QUrl::fromLocalFile(m_pendingSelectedPath).toString(QUrl::FullyEncoded));
    }

    const QDBusMessage showReply = m_dialog->call(QStringLiteral("show"));
    if (showReply.type() != QDBusMessage::ReplyMessage) {
        const QString detail = showReply.errorMessage().isEmpty()
                                   ? showReply.errorName() : showReply.errorMessage();
        fail(tr("无法打开 deepin 文件管理器：%1").arg(detail));
        return false;
    }

    // 对话框是独立进程窗口：show 后再请求一次激活，避免被模态的设置窗口压在后面。
    QTimer::singleShot(80, this, [this]() {
        if (m_busy && m_dialog)
            m_dialog->call(QStringLiteral("winId"));
    });

    startHeartbeat();
    return true;
}

void SystemFileDialog::close()
{
    if (!m_busy)
        return;
    if (m_dialog)
        m_dialog->call(QStringLiteral("reject"));
    cleanup();
    emit cancelled();
}

void SystemFileDialog::onAccepted()
{
    if (!m_busy || !m_dialog)
        return;

    QStringList urls;
    const QDBusMessage reply = m_dialog->call(QStringLiteral("selectedUrls"));
    if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
        const QVariant arg = reply.arguments().constFirst();
        urls = qdbus_cast<QStringList>(arg);
    }

    const Mode mode = m_mode;
    QString fallbackDir;
    if (mode == Mode::Directory && urls.isEmpty()) {
        // DFM 目录模式允许不选中任何条目直接点「选择」：此时 selectedUrls 为空，
        // 当前所在目录才是用户选中的文件夹（取 directory 属性）。
        fallbackDir = m_dialog->property("directory").toString().trimmed();
    }
    cleanup();

    QString path;
    for (const QString &raw : urls) {
        const QString candidate = raw.trimmed();
        if (candidate.isEmpty())
            continue;
        const QUrl url(candidate);
        path = url.isLocalFile() ? url.toLocalFile() : candidate;
        break;
    }
    if (path.isEmpty() && mode == Mode::Directory)
        path = fallbackDir;
    path = QDir::cleanPath(path);

    const QFileInfo info(path);
    if (mode == Mode::Directory) {
        if (path.isEmpty() || !info.exists() || !info.isDir()) {
            emit failed(tr("所选位置不是文件夹，请重新选择。"));
            return;
        }
        emit directorySelected(info.absoluteFilePath());
        return;
    }

    if (path.isEmpty() || !info.exists() || !info.isFile()) {
        emit failed(tr("所选文件不存在或不是普通文件，请重新选择 ISO 镜像。"));
        return;
    }
    if (info.suffix().compare(QStringLiteral("iso"), Qt::CaseInsensitive) != 0) {
        emit failed(tr("仅支持 .iso 镜像文件，请重新选择。"));
        return;
    }
    emit fileSelected(info.absoluteFilePath());
}

void SystemFileDialog::onRejected()
{
    if (!m_busy)
        return;
    cleanup();
    emit cancelled();
}

void SystemFileDialog::onServiceDestroyed()
{
    if (!m_busy)
        return;
    cleanup();
    emit cancelled();
}
