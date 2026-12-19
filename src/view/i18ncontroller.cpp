#include "i18ncontroller.h"

#include "base/appconfig.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QLibraryInfo>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QTranslator>

I18nController::I18nController(QQmlApplicationEngine *engine, const QString &qmPath,
                               QObject *parent, AppConfig *config)
    : QObject(parent)
    , m_engine(engine)
    , m_config(config)
    , m_qmPath(qmPath)
{
}

I18nController::~I18nController()
{
    if (m_appTranslator)
        QCoreApplication::removeTranslator(m_appTranslator);
    if (m_qtTranslator)
        QCoreApplication::removeTranslator(m_qtTranslator);
}

QString I18nController::languageMode() const
{
    return m_mode;
}

void I18nController::applyQtTranslations(const QString &locale)
{
    if (m_qtTranslator) {
        QCoreApplication::removeTranslator(m_qtTranslator);
        delete m_qtTranslator;
        m_qtTranslator = nullptr;
    }
    if (locale.startsWith(QStringLiteral("zh"))) {
        m_qtTranslator = new QTranslator(this);
        if (!m_qtTranslator->load(QStringLiteral("qtbase_") + locale,
                                  QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
            delete m_qtTranslator;
            m_qtTranslator = nullptr;
        } else {
            QCoreApplication::installTranslator(m_qtTranslator);
        }
    }
}

bool I18nController::setLanguage(const QString &mode)
{
    if (mode != QStringLiteral("system") && mode != QStringLiteral("zh_CN")
        && mode != QStringLiteral("en_US"))
        return false;

    // 1) 卸掉旧的应用翻译。
    if (m_appTranslator) {
        QCoreApplication::removeTranslator(m_appTranslator);
        delete m_appTranslator;
        m_appTranslator = nullptr;
    }

    const QString locale = (mode == QStringLiteral("system"))
                               ? QLocale::system().name()
                               : mode;

    // 2) 英文装 en.qm（把中文源翻成英文）；中文/默认回落中文源文案。
    if (locale.startsWith(QStringLiteral("en")) && QFile::exists(m_qmPath)) {
        m_appTranslator = new QTranslator(this);
        if (!m_appTranslator->load(m_qmPath)) {
            delete m_appTranslator;
            m_appTranslator = nullptr;
        } else {
            QCoreApplication::installTranslator(m_appTranslator);
        }
    }

    // 3) Qt 内建文案：中文装 qtbase_zh_CN。
    applyQtTranslations(locale);

    // 4) 关键：让所有 QML qsTr() 重新求值（P0 已实证）。
    m_mode = mode;
    if (m_engine)
        m_engine->retranslate();

    // 5) 持久化到 AppConfig（DConfig ui/language），退出重开后由 main_qml 读取恢复。
    //    仅当与已保存值不同才写入（启动时按配置调用不产生多余写入）。
    if (m_config && m_config->languageMode() != mode) {
        if (!m_config->setLanguageMode(mode))
            qWarning() << "[I18n] failed to persist ui/language:" << mode;
    }

    emit languageChanged(mode);
    return true;
}
