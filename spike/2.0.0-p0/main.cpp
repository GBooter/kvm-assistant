// P0-S1 最小 QML demo：验证 DApplication + QQmlApplicationEngine + DTK QML 类型
// + 运行时语言切换（QTranslator 装卸 + QQmlEngine::retranslate()）。
// 依据：实施计划 §7 第一步 1/2/3；【方案】§2.6。
#include <DApplication>
#include <DGuiApplicationHelper>

#include <QCommandLineParser>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QLibraryInfo>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QTranslator>
#include <QUrl>

#include "uitokens_bridge.h"

DWIDGET_USE_NAMESPACE

// 复刻产品 main.cpp 的 translator 装卸逻辑，但增加「卸旧装新 + retranslate」。
class P0I18n : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString languageMode READ languageMode NOTIFY languageChanged)
public:
    explicit P0I18n(QQmlApplicationEngine *engine, QObject *parent = nullptr)
        : QObject(parent), m_engine(engine)
    {
    }

    QString languageMode() const { return m_mode; }

    // mode: system / zh_CN / en_US
    Q_INVOKABLE bool setLanguage(const QString &mode)
    {
        // 1) 卸掉当前自定义 translator
        if (m_translator) {
            QCoreApplication::removeTranslator(m_translator);
            delete m_translator;
            m_translator = nullptr;
        }
        if (m_qtTranslator) {
            QCoreApplication::removeTranslator(m_qtTranslator);
            delete m_qtTranslator;
            m_qtTranslator = nullptr;
        }

        const QString locale = (mode == QStringLiteral("system"))
                                   ? QLocale::system().name()
                                   : mode;

        // 2) 源文案是中文（沿用产品约定，【方案】§3.2）；英文装 p0_en.qm 把中文翻成英文，
        //    中文/默认不装应用 qm，直接回落中文源文案。验证 §4.5「英文缺失回落中文源」。
        const QString appQm = QStringLiteral(P0_QM_PATH);
        if (locale.startsWith(QStringLiteral("en")) && QFile::exists(appQm)) {
            m_translator = new QTranslator(this);
            if (!m_translator->load(appQm)) {
                delete m_translator;
                m_translator = nullptr;
            } else {
                QCoreApplication::installTranslator(m_translator);
            }
        }

        // 3) Qt 内建文案：中文装 qtbase_zh_CN（验证 §4.5 Qt/DTK 内建行为）；
        //    英文不装 Qt 翻译，回落 Qt 英文源文案。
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

        // 4) 关键：让所有 QML qsTr() 重新求值（§2.6 步骤 2）
        m_mode = mode;
        m_engine->retranslate();
        emit languageChanged(mode);
        qInfo() << "[P0-I18N] setLanguage:" << mode << "-> retranslate() done";
        return true;
    }

signals:
    void languageChanged(const QString &mode);

private:
    QQmlApplicationEngine *m_engine = nullptr;
    QTranslator *m_translator = nullptr;
    QTranslator *m_qtTranslator = nullptr;
    QString m_mode = QStringLiteral("system");
};

int main(int argc, char *argv[])
{
    DApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("kvmassistant"));
    app.setApplicationName(QStringLiteral("kvm-assistant-p0-spike"));

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addOption({QStringLiteral("lang"),
                      QStringLiteral("初始语言：system / zh_CN / en_US（默认 system）"),
                      QStringLiteral("system")});
    parser.process(app);

    QQmlApplicationEngine engine;

    // Tokens 桥：把 base/uitokens 的真实 roleColor 暴露给 QML，验证亮/暗切换（§2.4 Tokens 单例）
    UITokensBridge tokens;
    engine.rootContext()->setContextProperty(QStringLiteral("Tokens"), &tokens);

    // I18n 桥：QML 按钮点击切换语言，即时生效
    P0I18n i18n(&engine);
    engine.rootContext()->setContextProperty(QStringLiteral("I18n"), &i18n);

    const QUrl url(QStringLiteral("qrc:/P0/Minimal.qml"));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     []() {
                         qCritical() << "[P0] QML objectCreationFailed";
                         QCoreApplication::exit(-1);
                     },
                     Qt::QueuedConnection);

    engine.load(url);
    if (engine.rootObjects().isEmpty()) {
        qCritical() << "[P0] no root objects, quit";
        return -1;
    }

    // 应用初始语言（load 之后 retranslate，验证 QML 已建好再切也生效）
    i18n.setLanguage(parser.value(QStringLiteral("lang")));

    qInfo() << "[P0] minimal demo loaded OK";
    return app.exec();
}

#include "main.moc"
