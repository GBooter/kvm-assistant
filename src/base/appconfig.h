#ifndef KVM_ASSISTANT_APPCONFIG_H
#define KVM_ASSISTANT_APPCONFIG_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariant>

namespace Dtk {
namespace Core {
class DConfig;
}
}

// DConfig 封装：meta 未安装或后端不可用时回退代码默认值，不阻塞启动。
class AppConfig : public QObject
{
    Q_OBJECT

public:
    explicit AppConfig(QObject *parent = nullptr);

    static QString appId();
    static QString configId();

    bool available() const;

    QString isoDirectory() const;
    QStringList isoScanDirs() const;
    bool autoOpenViewer() const;
    bool confirmForceOff() const;
    bool autoResumeSetup() const;
    QString poolDefault() const;

private:
    QVariant value(const QString &key, const QVariant &fallback) const;

    Dtk::Core::DConfig *m_config = nullptr;
};

#endif // KVM_ASSISTANT_APPCONFIG_H
