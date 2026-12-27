#ifndef KVM_ASSISTANT_VIEW_VIEWERINSTALLCONTROLLER_H
#define KVM_ASSISTANT_VIEW_VIEWERINSTALLCONTROLLER_H

// 外部显示后端（virt-viewer）的安装桥接控制器，QML context property "ViewerInstall"。
// 仅处理 virt-viewer 单个包的安装：先 PackageKit Resolve→InstallPackages，
// PackageKit 不可用/失败时降级到受限 apt 助手（helper 白名单只放行 virt-viewer）。
// 不阻塞主线程，所有事务均异步；与 EnvController 共享 PackageKitService 时由调用方
// 通过 busy 状态避免并发事务。

#include "base/helperclient.h"
#include "base/packagekitservice.h"

#include <QObject>
#include <QString>

class ViewerInstallController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool installed READ installed NOTIFY installedChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString statusKey READ statusKey NOTIFY statusChanged)
    Q_PROPERTY(QString statusDetail READ statusDetail NOTIFY statusChanged)

public:
    explicit ViewerInstallController(PackageKitService *packageKit, HelperClient *helper,
                                     QObject *parent = nullptr);

    bool installed() const { return m_installed; }
    bool busy() const { return m_busy; }
    QString statusKey() const { return m_statusKey; }
    QString statusDetail() const { return m_statusDetail; }

    // 纯函数：显式路径存在且可执行时用它，否则从 PATH 查 virt-viewer。
    static QString resolveProgram(const QString &program);

    Q_INVOKABLE void check(const QString &program = QString());
    Q_INVOKABLE void install(const QString &program = QString());

signals:
    void installedChanged();
    void busyChanged();
    void statusChanged();

private slots:
    void onPkPackage(const QString &packageId, uint info);
    void onPkFinished(PackageKitService::Exit exit, const QString &detail);
    void onPkError(uint errorCode, const QString &message);
    void onHelperFinished(HelperClient::Result result, const QString &output,
                          const QString &error);

private:
    enum class Phase { Idle, Resolve, Install, Apt };

    void setInstalled(bool value);
    void setBusy(bool value);
    void setStatus(const QString &key, const QString &detail = QString());
    void beginAptFallback(const QString &reason);
    void finish(bool ok, const QString &key, const QString &detail = QString());

    PackageKitService *m_packageKit = nullptr;
    HelperClient *m_helper = nullptr;
    Phase m_phase = Phase::Idle;
    QString m_program;
    QString m_resolvedId;
    QString m_statusKey;
    QString m_statusDetail;
    bool m_installed = false;
    bool m_busy = false;
    bool m_aptTried = false;
};

#endif // KVM_ASSISTANT_VIEW_VIEWERINSTALLCONTROLLER_H
