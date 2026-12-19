#ifndef KVM_ASSISTANT_VIEW_I18NCONTROLLER_H
#define KVM_ASSISTANT_VIEW_I18NCONTROLLER_H

// 2.0.0 P1：运行时语言切换控制器，作为 QML context property "I18n"。
// 复刻 P0-S1 已实证的「卸旧装新 + retranslate()」流程（report.md §2）。
// 源文案为中文；英文装 en.qm；中文/跟随系统回落中文源 + 装 qtbase_zh_CN。

#include <QObject>
#include <QString>

class AppConfig;
class QQmlApplicationEngine;
class QTranslator;

class I18nController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString languageMode READ languageMode WRITE setLanguage NOTIFY languageChanged)

public:
    explicit I18nController(QQmlApplicationEngine *engine, const QString &qmPath,
                            QObject *parent = nullptr, AppConfig *config = nullptr);
    ~I18nController() override;

    QString languageMode() const;

public slots:
    // mode: system / zh_CN / en_US；返回是否成功（QML 可调用）。
    Q_INVOKABLE bool setLanguage(const QString &mode);

signals:
    void languageChanged(const QString &mode);

private:
    void applyQtTranslations(const QString &locale);

    QQmlApplicationEngine *m_engine = nullptr;
    AppConfig *m_config = nullptr;
    QString m_qmPath;
    QString m_mode = QStringLiteral("system");
    QTranslator *m_appTranslator = nullptr;
    QTranslator *m_qtTranslator = nullptr;
};

#endif // KVM_ASSISTANT_VIEW_I18NCONTROLLER_H
