#include "appconfig.h"

#include <DConfig>

DCORE_USE_NAMESPACE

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

bool AppConfig::downloadAccelerate() const
{
    return value(QStringLiteral("downloadAccelerate"), false).toBool();
}

bool AppConfig::downloadAccelerateEnabled()
{
    AppConfig config;
    return config.downloadAccelerate();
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
