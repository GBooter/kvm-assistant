#include "view/viewerinstallcontroller.h"

#include <QFileInfo>
#include <QStandardPaths>

ViewerInstallController::ViewerInstallController(PackageKitService *packageKit,
                                                 HelperClient *helper, QObject *parent)
    : QObject(parent)
    , m_packageKit(packageKit)
    , m_helper(helper)
{
    setObjectName(QStringLiteral("viewerInstallController"));
    if (m_packageKit) {
        connect(m_packageKit, &PackageKitService::package,
                this, &ViewerInstallController::onPkPackage);
        connect(m_packageKit, &PackageKitService::finished,
                this, &ViewerInstallController::onPkFinished);
        connect(m_packageKit, &PackageKitService::errorOccurred,
                this, &ViewerInstallController::onPkError);
    }
    if (m_helper) {
        connect(m_helper, &HelperClient::finished,
                this, &ViewerInstallController::onHelperFinished);
    }
    check();
}

QString ViewerInstallController::resolveProgram(const QString &program)
{
    const QString trimmed = program.trimmed();
    if (!trimmed.isEmpty())
        return QFileInfo(trimmed).isExecutable() ? trimmed : QString();
    return QStandardPaths::findExecutable(QStringLiteral("virt-viewer"));
}

void ViewerInstallController::check(const QString &program)
{
    if (m_busy) {
        m_program = program;
        return;
    }
    m_program = program;
    const bool nowInstalled = !resolveProgram(m_program).isEmpty();
    setInstalled(nowInstalled);
    setStatus(nowInstalled ? QStringLiteral("installed") : QStringLiteral("missing"));
}

void ViewerInstallController::install(const QString &program)
{
    if (m_busy)
        return;

    check(program);
    // 自定义路径无效时，安装后改从 PATH 验证，避免安装成功却仍判定缺失。
    if (!m_program.trimmed().isEmpty() && resolveProgram(m_program).isEmpty())
        m_program.clear();
    if (m_installed) {
        setStatus(QStringLiteral("done"));
        return;
    }
    if ((m_helper && m_helper->isRunning()) || (m_packageKit && m_packageKit->isBusy())) {
        setStatus(QStringLiteral("busy"));
        return;
    }

    setBusy(true);
    m_aptTried = false;
    m_resolvedId.clear();
    if (m_packageKit && !m_packageKit->isBusy()
        && m_packageKit->beginTransaction(PackageKitService::Method::Resolve,
                                          {QStringLiteral("virt-viewer")})) {
        m_phase = Phase::Resolve;
        setStatus(QStringLiteral("resolving"));
        return;
    }
    beginAptFallback(QStringLiteral("PackageKit 不可用"));
}

void ViewerInstallController::onPkPackage(const QString &packageId, uint info)
{
    if (m_phase != Phase::Resolve)
        return;
    // PkInfoEnum: installed=1 / available=2；只取可安装的候选包。
    if (info == 2 && PackageKitService::packageNameFromId(packageId) == QLatin1String("virt-viewer"))
        m_resolvedId = packageId;
}

void ViewerInstallController::onPkFinished(PackageKitService::Exit exit, const QString &detail)
{
    if (m_phase == Phase::Resolve) {
        const bool resolved = (exit == PackageKitService::Exit::Success
                               || exit == PackageKitService::Exit::NeedRestart)
                              && !m_resolvedId.isEmpty();
        if (resolved && m_packageKit
            && m_packageKit->beginTransaction(PackageKitService::Method::InstallPackages,
                                              {m_resolvedId})) {
            m_phase = Phase::Install;
            setStatus(QStringLiteral("installing"));
            return;
        }
        beginAptFallback(detail.isEmpty() ? QStringLiteral("PackageKit 无法解析 virt-viewer 包")
                                          : detail);
        return;
    }

    if (m_phase == Phase::Install) {
        if (exit == PackageKitService::Exit::Success
            || exit == PackageKitService::Exit::NeedRestart) {
            finish(true, QStringLiteral("done"));
        } else if (exit == PackageKitService::Exit::Cancelled
                   || PackageKitService::isAuthorizationDenied(detail)) {
            finish(false, QStringLiteral("cancelled"));
        } else {
            beginAptFallback(detail.isEmpty() ? QStringLiteral("PackageKit 安装事务失败") : detail);
        }
    }
}

void ViewerInstallController::onPkError(uint errorCode, const QString &message)
{
    if (m_phase == Phase::Idle)
        return;
    const QString resolved = PackageKitService::errorMessage(errorCode, message);
    if (PackageKitService::isBusyError(errorCode, resolved)) {
        beginAptFallback(resolved);
        return;
    }
    finish(false, QStringLiteral("failed"), resolved);
}

void ViewerInstallController::beginAptFallback(const QString &reason)
{
    if (m_aptTried) {
        finish(false, QStringLiteral("failed"), reason);
        return;
    }
    m_aptTried = true;
    if (m_helper && m_helper->aptPackages(true, {QStringLiteral("virt-viewer")})) {
        m_phase = Phase::Apt;
        setStatus(QStringLiteral("apt"));
        return;
    }
    finish(false, QStringLiteral("unavailable"), reason);
}

void ViewerInstallController::onHelperFinished(HelperClient::Result result,
                                               const QString &output, const QString &error)
{
    if (m_phase != Phase::Apt)
        return;
    if (result == HelperClient::Result::Success) {
        finish(true, QStringLiteral("done"));
    } else if (result == HelperClient::Result::Cancelled) {
        finish(false, QStringLiteral("cancelled"));
    } else {
        finish(false, QStringLiteral("failed"),
               error.isEmpty() ? output : error);
    }
}

void ViewerInstallController::finish(bool ok, const QString &key, const QString &detail)
{
    m_phase = Phase::Idle;
    setBusy(false);
    if (ok) {
        const QString resolved = resolveProgram(m_program);
        if (resolved.isEmpty()) {
            setInstalled(false);
            setStatus(QStringLiteral("failed"), QStringLiteral("安装事务完成，但未检测到 virt-viewer"));
            return;
        }
        setInstalled(true);
        setStatus(key);
        return;
    }
    setStatus(key, detail);
}

void ViewerInstallController::setInstalled(bool value)
{
    if (m_installed == value)
        return;
    m_installed = value;
    emit installedChanged();
}

void ViewerInstallController::setBusy(bool value)
{
    if (m_busy == value)
        return;
    m_busy = value;
    emit busyChanged();
}

void ViewerInstallController::setStatus(const QString &key, const QString &detail)
{
    if (m_statusKey == key && m_statusDetail == detail)
        return;
    m_statusKey = key;
    m_statusDetail = detail;
    emit statusChanged();
}
