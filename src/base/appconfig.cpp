#include "appconfig.h"

#include <DConfig>

DCORE_USE_NAMESPACE

AppConfig::AppConfig(QObject *parent)
    : QObject(parent)
{
    m_config = DConfig::create(appId(), configId(), QString(), this);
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
