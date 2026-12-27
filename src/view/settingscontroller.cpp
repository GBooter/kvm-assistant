#include "settingscontroller.h"

#include "base/appconfig.h"
#include "base/isolibrary.h"
#include "base/settingslogic.h"

#include <QDir>
#include <QSettings>
#include <QStandardPaths>

namespace {

constexpr char kLegacyExtraDirsKey[] = "iso/extraDirs";
constexpr char kScanDirsInitializedKey[] = "iso/scanDirsInitialized";

QStringList legacyExtraDirs()
{
    QSettings settings;
    return settings.value(QLatin1String(kLegacyExtraDirsKey)).toStringList();
}

bool scanDirsInitialized()
{
    QSettings settings;
    return settings.value(QLatin1String(kScanDirsInitializedKey), false).toBool();
}

} // namespace

SettingsController::SettingsController(AppConfig *config, QObject *parent)
    : QObject(parent)
    , m_config(config)
{
    if (m_config) {
        // DConfig 外部变更（如其它实例/后端通知）时同步属性通知，保证首选项绑定刷新。
        connect(m_config, &AppConfig::changed, this, [this](const QString &key) {
            if (key == QLatin1String("confirmForceOff"))
                emit confirmForceOffChanged();
            else if (key == QLatin1String("autoResumeSetup"))
                emit autoResumeSetupChanged();
            else if (key == QLatin1String("autoOpenViewer"))
                emit autoOpenViewerChanged();
            else if (key == QLatin1String("tabbedViewerMode"))
                emit tabbedViewerModeChanged();
            else if (key == QLatin1String("downloadAccelerate"))
                emit downloadAccelerateChanged();
            else if (key == QLatin1String("isoDirectory"))
                emit isoDirectoryChanged();
            else if (key == QLatin1String("isoScanDirs"))
                emit isoScanDirsChanged();
            else if (key == QLatin1String("poolDefault"))
                emit poolDefaultChanged();
            else if (key == QLatin1String("consoleBackend"))
                emit consoleBackendChanged();
            else if (key == QLatin1String("viewerProgram"))
                emit viewerProgramChanged();
            else if (key == QLatin1String("themeMode"))
                emit themeModeChanged();
            else if (key == QLatin1String("startupBehavior"))
                emit startupBehaviorChanged();
            else if (key == QLatin1String("downloadDir"))
                emit downloadDirChanged();
        });
    }
}

bool SettingsController::available() const
{
    return m_config && m_config->available();
}

bool SettingsController::confirmForceOff() const
{
    return m_config ? m_config->confirmForceOff() : true;
}

void SettingsController::setConfirmForceOff(bool value)
{
    if (!m_config || m_config->confirmForceOff() == value)
        return;
    m_config->setConfirmForceOff(value);
    emit confirmForceOffChanged();
}

bool SettingsController::autoResumeSetup() const
{
    return m_config ? m_config->autoResumeSetup() : true;
}

void SettingsController::setAutoResumeSetup(bool value)
{
    if (!m_config || m_config->autoResumeSetup() == value)
        return;
    m_config->setAutoResumeSetup(value);
    emit autoResumeSetupChanged();
}

bool SettingsController::autoOpenViewer() const
{
    return m_config ? m_config->autoOpenViewer() : true;
}

void SettingsController::setAutoOpenViewer(bool value)
{
    if (!m_config || m_config->autoOpenViewer() == value)
        return;
    m_config->setAutoOpenViewer(value);
    emit autoOpenViewerChanged();
}

bool SettingsController::tabbedViewerMode() const
{
    return m_config ? m_config->tabbedViewerMode() : true;
}

void SettingsController::setTabbedViewerMode(bool value)
{
    if (!m_config || m_config->tabbedViewerMode() == value)
        return;
    m_config->setTabbedViewerMode(value);
    emit tabbedViewerModeChanged();
}

bool SettingsController::downloadAccelerate() const
{
    return m_config ? m_config->downloadAccelerate() : false;
}

void SettingsController::setDownloadAccelerate(bool value)
{
    if (!m_config || m_config->downloadAccelerate() == value)
        return;
    m_config->setDownloadAccelerate(value);
    emit downloadAccelerateChanged();
}

QString SettingsController::isoDirectory() const
{
    return m_config ? m_config->isoDirectory() : QString();
}

void SettingsController::setIsoDirectory(const QString &value)
{
    if (!m_config || m_config->isoDirectory() == value)
        return;
    m_config->setIsoDirectory(value);
    emit isoDirectoryChanged();
}

QStringList SettingsController::isoScanDirs() const
{
    const QStringList configured = m_config ? m_config->isoScanDirs() : QStringList();
    // 与 IsoController::scanDirs() 同一套有效目录规则：配置列表非空按配置；已显式保存（含删空）按空；
    // 首次运行回退可见默认行 / 旧版遗留目录。界面展示与真实扫描永远一致。
    return settingslogic::effectiveScanDirs(configured, legacyExtraDirs(),
                                            isolibrary::defaultScanDirs(),
                                            scanDirsInitialized());
}

void SettingsController::setIsoScanDirs(const QStringList &value)
{
    if (!m_config || m_config->isoScanDirs() == value)
        return;
    m_config->setIsoScanDirs(value);
    emit isoScanDirsChanged();
}

QVariantList SettingsController::isoQuickDirs() const
{
    QVariantList list;
    const QStringList current = isoScanDirs();
    const auto addCandidate = [this, &list, &current](const QString &key, const QString &location) {
        const QString path = settingslogic::normalizedDir(location);
        if (path.isEmpty() || !QDir(path).exists())
            return;
        QVariantMap map;
        map.insert(QStringLiteral("key"), key);
        map.insert(QStringLiteral("path"), path);
        map.insert(QStringLiteral("added"), current.contains(path));
        list.append(map);
    };
    addCandidate(QStringLiteral("downloads"),
                 QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    addCandidate(QStringLiteral("desktop"),
                 QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
    return list;
}

QString SettingsController::poolDefault() const
{
    return m_config ? m_config->poolDefault() : QStringLiteral("default");
}

void SettingsController::setPoolDefault(const QString &value)
{
    if (!m_config || m_config->poolDefault() == value)
        return;
    m_config->setPoolDefault(value);
    emit poolDefaultChanged();
}

QString SettingsController::consoleBackend() const
{
    return m_config ? m_config->consoleBackend() : QStringLiteral("builtin");
}

void SettingsController::setConsoleBackend(const QString &value)
{
    if (!m_config || m_config->consoleBackend() == value)
        return;
    m_config->setConsoleBackend(value);
    emit consoleBackendChanged();
}

QString SettingsController::viewerProgram() const
{
    return m_config ? m_config->viewerProgram() : QString();
}

void SettingsController::setViewerProgram(const QString &value)
{
    const QString cleaned = value.trimmed();
    if (!m_config || m_config->viewerProgram() == cleaned)
        return;
    m_config->setViewerProgram(cleaned);
    emit viewerProgramChanged();
}

QString SettingsController::themeMode() const
{
    return m_config ? m_config->themeMode() : QStringLiteral("system");
}

void SettingsController::setThemeMode(const QString &value)
{
    if (!m_config || m_config->themeMode() == value)
        return;
    m_config->setThemeMode(value);
    emit themeModeChanged();
}

QString SettingsController::startupBehavior() const
{
    return m_config ? m_config->startupBehavior() : QStringLiteral("home");
}

void SettingsController::setStartupBehavior(const QString &value)
{
    if (!m_config || m_config->startupBehavior() == value)
        return;
    m_config->setStartupBehavior(value);
    emit startupBehaviorChanged();
}

QString SettingsController::downloadDir() const
{
    return m_config ? m_config->downloadDir() : QString();
}

void SettingsController::setDownloadDir(const QString &value)
{
    const QString cleaned = value.trimmed();
    if (!m_config || m_config->downloadDir() == cleaned)
        return;
    m_config->setDownloadDir(cleaned);
    emit downloadDirChanged();
}

bool SettingsController::applyIsoDirectory(const QString &directory)
{
    if (!m_config)
        return false;
    const QString value = settingslogic::normalizedDir(directory);
    if (m_config->isoDirectory() != value) {
        m_config->setIsoDirectory(value);
        emit isoDirectoryChanged();
    }
    return m_config->available() && m_config->isoDirectory() == value;
}

bool SettingsController::applyIsoScanDirs(const QStringList &dirs)
{
    if (!m_config)
        return false;
    const QStringList cleaned = settingslogic::normalizeScanDirs(dirs);
    if (m_config->isoScanDirs() != cleaned) {
        if (!m_config->setIsoScanDirs(cleaned))
            return false;
        if (m_config->isoScanDirs() != cleaned)
            return false;
    }

    // 显式保存（包括保存空列表）后标记已初始化：后续空列表表示“不扫描任何目录”，不再回退默认目录。
    QSettings settings;
    if (settings.contains(QLatin1String(kLegacyExtraDirsKey))) {
        settings.remove(QLatin1String(kLegacyExtraDirsKey));
        settings.sync();
    }
    settings.setValue(QLatin1String(kScanDirsInitializedKey), true);
    settings.sync();
    emit isoScanDirsChanged();
    return m_config->available() && m_config->isoScanDirs() == cleaned;
}

bool SettingsController::applyIsoScanDirsText(const QString &text)
{
    return applyIsoScanDirs(settingslogic::parseScanDirs(text));
}

bool SettingsController::applyPoolDefault(const QString &pool)
{
    if (!m_config)
        return false;
    const QString value = pool.trimmed();
    if (m_config->poolDefault() != value) {
        m_config->setPoolDefault(value);
        emit poolDefaultChanged();
    }
    return m_config->available() && m_config->poolDefault() == value;
}

bool SettingsController::applyConsoleBackend(const QString &mode)
{
    if (!m_config)
        return false;
    const QString target = (mode == QLatin1String("external")) ? QStringLiteral("external")
                                                               : QStringLiteral("builtin");
    if (m_config->consoleBackend() != target) {
        m_config->setConsoleBackend(target);
        emit consoleBackendChanged();
    }
    return m_config->consoleBackend() == target;
}

bool SettingsController::applyViewerProgram(const QString &program)
{
    if (!m_config)
        return false;
    const QString value = program.trimmed();
    if (m_config->viewerProgram() != value) {
        m_config->setViewerProgram(value);
        emit viewerProgramChanged();
    }
    return m_config->viewerProgram() == value;
}

bool SettingsController::applyThemeMode(const QString &mode)
{
    if (!m_config)
        return false;
    const QString target = (mode == QLatin1String("light") || mode == QLatin1String("dark"))
                               ? mode : QStringLiteral("system");
    if (m_config->themeMode() != target) {
        m_config->setThemeMode(target);
        emit themeModeChanged();
    }
    return m_config->themeMode() == target;
}

bool SettingsController::applyStartupBehavior(const QString &mode)
{
    if (!m_config)
        return false;
    const QString target = mode == QLatin1String("restore") ? mode : QStringLiteral("home");
    if (m_config->startupBehavior() != target) {
        m_config->setStartupBehavior(target);
        emit startupBehaviorChanged();
    }
    return m_config->startupBehavior() == target;
}

bool SettingsController::applyDownloadDir(const QString &directory)
{
    if (!m_config)
        return false;
    const QString value = settingslogic::normalizedDir(directory);
    if (m_config->downloadDir() != value) {
        m_config->setDownloadDir(value);
        emit downloadDirChanged();
    }
    return m_config->downloadDir() == value;
}

QString SettingsController::isoStartDir() const
{
    // 设计约定：未设置起始位置时默认打开主目录（首选项文案「默认（主目录）」与之一致）。
    return settingslogic::isoStartDir(isoDirectory(), QDir::homePath());
}
