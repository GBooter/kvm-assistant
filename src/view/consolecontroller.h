#ifndef KVM_ASSISTANT_VIEW_CONSOLECONTROLLER_H
#define KVM_ASSISTANT_VIEW_CONSOLECONTROLLER_H

// 2.0.0 P6：控制台协调控制器（QML 侧 context property "ConsoleCtl"）。
// 承接 1.5.0 ConsoleTabWidget 的会话语义：一个 VM 至多一个 SPICE 会话、打开幂等、
// 关闭只断显示不碰电源、非当前标签降频；电源/ISO 门控继续由 Shell.powerActions 与 IsoCtl 提供。
// 端点来源：优先显式传入的 SECURE XML（spicegraphics::parse），否则用 DomainDetail 的
// spiceListen/spicePort 构造等价 XML（密码需要 SECURE XML 注入；不修改 src/base 接口）。
// 依据：实施计划 P6、【方案】§8.2、设计图场景 2。

#include "base/libvirttypes.h"
#include "console/consolesessions.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QSize>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class AppConfig;
class LibvirtService;
class QProcess;
class ShellState;
class SpiceDisplaySession;

class ConsoleController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString domain READ domain NOTIFY activeChanged)
    Q_PROPERTY(QString currentDomain READ domain NOTIFY activeChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY stateChanged)
    Q_PROPERTY(QString peer READ peer NOTIFY stateChanged)
    Q_PROPERTY(QSize frameSize READ frameSize NOTIFY stateChanged)
    Q_PROPERTY(QString stats READ stats NOTIFY stateChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY stateChanged)
    Q_PROPERTY(QString backend READ backend NOTIFY backendChanged)
    Q_PROPERTY(bool externalRunning READ externalRunning NOTIFY externalChanged)
    Q_PROPERTY(bool spiceAvailable READ spiceAvailable CONSTANT)
    Q_PROPERTY(QVariantList sessions READ sessions NOTIFY sessionsChanged)
    Q_PROPERTY(int sessionCount READ sessionCount NOTIFY sessionsChanged)
    Q_PROPERTY(QString screenshotPath READ screenshotPath NOTIFY stateChanged)
    Q_PROPERTY(QString screenshotStatus READ screenshotStatus NOTIFY stateChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY stateChanged)

public:
    explicit ConsoleController(LibvirtService *libvirt, AppConfig *config = nullptr,
                               ShellState *shell = nullptr, QObject *parent = nullptr);
    ~ConsoleController() override;

    QString domain() const { return m_activeDomain; }
    bool connected() const;
    QString peer() const;
    QSize frameSize() const;
    QString stats() const;
    QString lastError() const { return m_lastError; }
    QString backend() const;
    bool externalRunning() const;
    bool spiceAvailable() const;
    QVariantList sessions() const;
    int sessionCount() const;
    QString screenshotPath() const { return m_screenshotPath; }
    QString screenshotStatus() const { return m_screenshotStatus; }
    QString statusMessage() const { return m_statusMessage; }

    // ---- QML 可调用命令 ----
    Q_INVOKABLE QString openConsole(const QString &domain, const QString &secureXml = QString());
    Q_INVOKABLE void closeConsole(const QString &domain = QString());
    Q_INVOKABLE void closeAll();
    Q_INVOKABLE QObject *displayFor(const QString &domain);
    // 只读取已有会话，不为关闭中的域重建（供 QML 画布会话绑定使用）。
    Q_INVOKABLE QObject *existingSession(const QString &domain) const;
    Q_INVOKABLE void setActiveDomain(const QString &domain);
    Q_INVOKABLE void sendCtrlAltDel();
    Q_INVOKABLE void sendKey(int key, bool pressed);
    Q_INVOKABLE void sendKeyCombo(const QString &combo);
    Q_INVOKABLE QString requestScreenshot(const QString &path = QString());
    Q_INVOKABLE QString openExternal(const QString &domain);
    Q_INVOKABLE QString switchToBuiltin(const QString &domain = QString());
    Q_INVOKABLE QString switchDisplayBackend(const QString &domain = QString());
    Q_INVOKABLE QVariantMap endpointFor(const QString &xml) const;

signals:
    void stateChanged();
    void sessionsChanged();
    void activeChanged(const QString &domain);
    void backendChanged();
    void externalChanged();
    void actionDispatched(const QString &action, const QVariantList &args);
    void actionRejected(const QString &message);

private slots:
    void onDomainDetailReady(const QString &name, libvirtdata::DomainDetail detail);
    void onDomainStateChanged(const QString &name, int state);
    void onExternalFinished();

private:
    SpiceDisplaySession *ensureSession(const QString &domain);
    SpiceDisplaySession *sessionFor(const QString &domain) const;
    QString connectSession(const QString &domain, const QString &host, int port,
                           const QString &password);
    void closeSession(const QString &domain);
    void stopExternalProcess();
    void refreshActiveState();
    QString reject(const QString &message);

    LibvirtService *m_libvirt = nullptr;
    AppConfig *m_config = nullptr;
    ShellState *m_shell = nullptr;
    console::ConsoleSessionManager m_manager;
    QHash<QString, SpiceDisplaySession *> m_sessions;
    QHash<QString, libvirtdata::DomainDetail> m_details;
    QString m_activeDomain;
    QString m_pendingOpen;
    QString m_lastError;
    QString m_screenshotPath;
    QString m_screenshotStatus;
    QString m_statusMessage;
    QString m_runtimeBackend;   // 运行期切换覆盖（空=遵循首选项）
    QString m_externalDomain;
    QSet<QString> m_closingDomains; // 防止关机信号与 QML 析构路径重入 closeConsole
    QProcess *m_externalProcess = nullptr;
};

#endif // KVM_ASSISTANT_VIEW_CONSOLECONTROLLER_H
