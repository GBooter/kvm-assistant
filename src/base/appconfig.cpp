#include "appconfig.h"

#include <DConfig>
#include <QSettings>

DCORE_USE_NAMESPACE

namespace {
// DConfig meta 缺少某键时 value() 返回调用方给定的 fallback；用哨兵区分“键缺失”与“键存在且为空/默认值”。
constexpr char kMissingKeySentinel[] = "__kvm_assistant_missing_key__";
} // namespace

AppConfig::AppConfig(QObject *parent)
    : QObject(parent)
{
    m_config = DConfig::create(appId(), configId(), QString(), this);
    if (m_config) {
        connect(m_config, &DConfig::valueChanged, this, &AppConfig::changed);
    }
}

QString AppConfig::appId()
{
    return QStringLiteral(APP_ID);
}

QString AppConfig::configId()
{
    return QStringLiteral(APP_CONFIG_ID);
}

bool AppConfig::available() const
{
    return m_config && m_config->isValid();
}

QVariant AppConfig::value(const QString &key, const QVariant &fallback) const
{
    return available() ? m_config->value(key, fallback) : fallback;
}

QString AppConfig::isoDirectory() const
{
    return value(QStringLiteral("isoDirectory"), QString()).toString();
}

QStringList AppConfig::isoScanDirs() const
{
    return value(QStringLiteral("isoScanDirs"), QStringList()).toStringList();
}

bool AppConfig::autoOpenViewer() const
{
    return value(QStringLiteral("autoOpenViewer"), true).toBool();
}

bool AppConfig::tabbedViewerMode() const
{
    // 单窗口标签页模式默认开启：DConfig meta 未安装/后端不可用时由此 fallback 兜底。
    return value(QStringLiteral("tabbedViewerMode"), true).toBool();
}

bool AppConfig::confirmForceOff() const
{
    return value(QStringLiteral("confirmForceOff"), true).toBool();
}

bool AppConfig::autoResumeSetup() const
{
    return value(QStringLiteral("autoResumeSetup"), true).toBool();
}

QString AppConfig::poolDefault() const
{
    return value(QStringLiteral("poolDefault"), QStringLiteral("default")).toString();
}

QString AppConfig::languageMode() const
{
    // 2.0.0 多语言：system 跟随系统；zh_CN / en_US 显式指定。
    // 非法值（含空串）一律回落 system，避免 DConfig 残留脏值导致界面语言异常。
    const QString mode = value(QStringLiteral("ui/language"), QStringLiteral("system")).toString();
    if (mode == QStringLiteral("system") || mode == QStringLiteral("zh_CN")
        || mode == QStringLiteral("en_US"))
        return mode;
    return QStringLiteral("system");
}

bool AppConfig::downloadAccelerate() const
{
    return value(QStringLiteral("downloadAccelerate"), false).toBool();
}

bool AppConfig::downloadAccelerateEnabled()
{
    AppConfig config;
    return config.downloadAccelerate();
}

QString AppConfig::consoleBackend() const
{
    const QString sentinel = QString::fromLatin1(kMissingKeySentinel);
    const QString stored = value(QStringLiteral("consoleBackend"), sentinel).toString();
    if (stored == QLatin1String("builtin") || stored == QLatin1String("external"))
        return stored;
    if (stored != sentinel)
        return QStringLiteral("builtin"); // meta 有键但值非法：回落默认，不读本机兜底
    // 旧 meta（未含该键）或开发环境：回退本机 QSettings，保证首选项可用。
    QSettings settings;
    const QString local = settings.value(QStringLiteral("ui/consoleBackend"),
                                         QStringLiteral("builtin")).toString();
    return local == QLatin1String("external") ? local : QStringLiteral("builtin");
}

QString AppConfig::viewerProgram() const
{
    const QString sentinel = QString::fromLatin1(kMissingKeySentinel);
    const QString stored = value(QStringLiteral("viewerProgram"), sentinel).toString();
    if (stored != sentinel)
        return stored;
    QSettings settings;
    return settings.value(QStringLiteral("ui/viewerProgram"), QString()).toString();
}

bool AppConfig::setConsoleBackend(const QString &backend)
{
    if (backend != QLatin1String("builtin") && backend != QLatin1String("external"))
        return false;
    const QString sentinel = QString::fromLatin1(kMissingKeySentinel);
    if (available() && value(QStringLiteral("consoleBackend"), sentinel).toString() != sentinel) {
        const bool ok = setValue(QStringLiteral("consoleBackend"), backend);
        if (ok && value(QStringLiteral("consoleBackend"), sentinel).toString() == backend)
            return true;
    }
    QSettings settings;
    settings.setValue(QStringLiteral("ui/consoleBackend"), backend);
    settings.sync();
    const bool ok = settings.status() == QSettings::NoError;
    if (ok)
        emit changed(QStringLiteral("consoleBackend"));
    return ok;
}

bool AppConfig::setViewerProgram(const QString &program)
{
    const QString cleaned = program.trimmed();
    const QString sentinel = QString::fromLatin1(kMissingKeySentinel);
    if (available() && value(QStringLiteral("viewerProgram"), sentinel).toString() != sentinel) {
        const bool ok = setValue(QStringLiteral("viewerProgram"), cleaned);
        if (ok && value(QStringLiteral("viewerProgram"), sentinel).toString() == cleaned)
            return true;
    }
    QSettings settings;
    settings.setValue(QStringLiteral("ui/viewerProgram"), cleaned);
    settings.sync();
    const bool ok = settings.status() == QSettings::NoError;
    if (ok)
        emit changed(QStringLiteral("viewerProgram"));
    return ok;
}

QString AppConfig::themeMode() const
{
    const QString sentinel = QString::fromLatin1(kMissingKeySentinel);
    const QString stored = value(QStringLiteral("themeMode"), sentinel).toString();
    if (stored == QLatin1String("system") || stored == QLatin1String("light")
        || stored == QLatin1String("dark"))
        return stored;
    if (stored != sentinel)
        return QStringLiteral("system");
    QSettings settings;
    const QString local = settings.value(QStringLiteral("ui/themeMode"),
                                         QStringLiteral("system")).toString();
    if (local == QLatin1String("light") || local == QLatin1String("dark"))
        return local;
    return QStringLiteral("system");
}

QString AppConfig::startupBehavior() const
{
    const QString sentinel = QString::fromLatin1(kMissingKeySentinel);
    const QString stored = value(QStringLiteral("startupBehavior"), sentinel).toString();
    if (stored == QLatin1String("home") || stored == QLatin1String("restore"))
        return stored;
    if (stored != sentinel)
        return QStringLiteral("home");
    QSettings settings;
    const QString local = settings.value(QStringLiteral("ui/startupBehavior"),
                                         QStringLiteral("home")).toString();
    return local == QLatin1String("restore") ? local : QStringLiteral("home");
}

QString AppConfig::downloadDir() const
{
    const QString sentinel = QString::fromLatin1(kMissingKeySentinel);
    const QString stored = value(QStringLiteral("downloadDir"), sentinel).toString();
    if (stored != sentinel)
        return stored;
    QSettings settings;
    return settings.value(QStringLiteral("ui/downloadDir"), QString()).toString();
}

bool AppConfig::setThemeMode(const QString &mode)
{
    if (mode != QLatin1String("system") && mode != QLatin1String("light")
        && mode != QLatin1String("dark"))
        return false;
    const QString sentinel = QString::fromLatin1(kMissingKeySentinel);
    if (available() && value(QStringLiteral("themeMode"), sentinel).toString() != sentinel) {
        const bool ok = setValue(QStringLiteral("themeMode"), mode);
        if (ok && value(QStringLiteral("themeMode"), sentinel).toString() == mode)
            return true;
    }
    QSettings settings;
    settings.setValue(QStringLiteral("ui/themeMode"), mode);
    settings.sync();
    const bool ok = settings.status() == QSettings::NoError;
    if (ok)
        emit changed(QStringLiteral("themeMode"));
    return ok;
}

bool AppConfig::setStartupBehavior(const QString &mode)
{
    if (mode != QLatin1String("home") && mode != QLatin1String("restore"))
        return false;
    const QString sentinel = QString::fromLatin1(kMissingKeySentinel);
    if (available() && value(QStringLiteral("startupBehavior"), sentinel).toString() != sentinel) {
        const bool ok = setValue(QStringLiteral("startupBehavior"), mode);
        if (ok && value(QStringLiteral("startupBehavior"), sentinel).toString() == mode)
            return true;
    }
    QSettings settings;
    settings.setValue(QStringLiteral("ui/startupBehavior"), mode);
    settings.sync();
    const bool ok = settings.status() == QSettings::NoError;
    if (ok)
        emit changed(QStringLiteral("startupBehavior"));
    return ok;
}

bool AppConfig::setDownloadDir(const QString &directory)
{
    const QString cleaned = directory.trimmed();
    const QString sentinel = QString::fromLatin1(kMissingKeySentinel);
    if (available() && value(QStringLiteral("downloadDir"), sentinel).toString() != sentinel) {
        const bool ok = setValue(QStringLiteral("downloadDir"), cleaned);
        if (ok && value(QStringLiteral("downloadDir"), sentinel).toString() == cleaned)
            return true;
    }
    QSettings settings;
    settings.setValue(QStringLiteral("ui/downloadDir"), cleaned);
    settings.sync();
    const bool ok = settings.status() == QSettings::NoError;
    if (ok)
        emit changed(QStringLiteral("downloadDir"));
    return ok;
}

bool AppConfig::setValue(const QString &key, const QVariant &value)
{
    if (!available() || m_config->isReadOnly(key))
        return false;
    m_config->setValue(key, value);
    return true;
}

bool AppConfig::setIsoDirectory(const QString &value)
{
    return setValue(QStringLiteral("isoDirectory"), value);
}

bool AppConfig::setIsoScanDirs(const QStringList &value)
{
    return setValue(QStringLiteral("isoScanDirs"), value);
}

bool AppConfig::setAutoOpenViewer(bool value)
{
    return setValue(QStringLiteral("autoOpenViewer"), value);
}

bool AppConfig::setTabbedViewerMode(bool value)
{
    return setValue(QStringLiteral("tabbedViewerMode"), value);
}

bool AppConfig::setConfirmForceOff(bool value)
{
    return setValue(QStringLiteral("confirmForceOff"), value);
}

bool AppConfig::setAutoResumeSetup(bool value)
{
    return setValue(QStringLiteral("autoResumeSetup"), value);
}

bool AppConfig::setDownloadAccelerate(bool value)
{
    return setValue(QStringLiteral("downloadAccelerate"), value);
}

bool AppConfig::setPoolDefault(const QString &value)
{
    return setValue(QStringLiteral("poolDefault"), value);
}

bool AppConfig::setLanguageMode(const QString &value)
{
    // 只接受 system / zh_CN / en_US，其他值拒绝，避免写入非法语言标识。
    if (value != QStringLiteral("system") && value != QStringLiteral("zh_CN")
        && value != QStringLiteral("en_US"))
        return false;
    return setValue(QStringLiteral("ui/language"), value);
}
