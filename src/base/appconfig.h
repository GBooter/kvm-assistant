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
    // 单窗口标签页模式：默认开启，集中管理已打开的显示；关闭时保持每台虚拟机独立窗口。
    bool tabbedViewerMode() const;
    bool confirmForceOff() const;
    bool autoResumeSetup() const;
    QString poolDefault() const;
    // M1-⑯：安装/升级前用 aria2 预取待下载的 .deb（默认关闭，开启会额外请求一次授权）。
    bool downloadAccelerate() const;
    static bool downloadAccelerateEnabled();

    // 写入失败（后端不可用/只读）返回 false；成功时 DConfig 的 valueChanged 会触发 changed()。
    bool setIsoDirectory(const QString &value);
    bool setIsoScanDirs(const QStringList &value);
    bool setAutoOpenViewer(bool value);
    bool setTabbedViewerMode(bool value);
    bool setConfirmForceOff(bool value);
    bool setAutoResumeSetup(bool value);
    bool setPoolDefault(const QString &value);
    bool setDownloadAccelerate(bool value);

signals:
    void changed(const QString &key);

private:
    QVariant value(const QString &key, const QVariant &fallback) const;
    bool setValue(const QString &key, const QVariant &value);

    Dtk::Core::DConfig *m_config = nullptr;
};

#endif // KVM_ASSISTANT_APPCONFIG_H
