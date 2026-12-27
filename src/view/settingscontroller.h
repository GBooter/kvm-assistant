#ifndef KVM_ASSISTANT_VIEW_SETTINGSCONTROLLER_H
#define KVM_ASSISTANT_VIEW_SETTINGSCONTROLLER_H

// 2.0.0 P1：首选项桥接控制器，作为 QML context property "Settings"。
// 暴露首选项全部可配置项（界面语言由 I18n 负责），桥接 base/AppConfig（DConfig 单一事实来源）。

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>

class AppConfig;

class SettingsController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool confirmForceOff READ confirmForceOff WRITE setConfirmForceOff NOTIFY confirmForceOffChanged)
    Q_PROPERTY(bool autoResumeSetup READ autoResumeSetup WRITE setAutoResumeSetup NOTIFY autoResumeSetupChanged)
    Q_PROPERTY(bool autoOpenViewer READ autoOpenViewer WRITE setAutoOpenViewer NOTIFY autoOpenViewerChanged)
    Q_PROPERTY(bool tabbedViewerMode READ tabbedViewerMode WRITE setTabbedViewerMode NOTIFY tabbedViewerModeChanged)
    Q_PROPERTY(bool downloadAccelerate READ downloadAccelerate WRITE setDownloadAccelerate NOTIFY downloadAccelerateChanged)
    Q_PROPERTY(QString isoDirectory READ isoDirectory WRITE setIsoDirectory NOTIFY isoDirectoryChanged)
    Q_PROPERTY(QStringList isoScanDirs READ isoScanDirs WRITE setIsoScanDirs NOTIFY isoScanDirsChanged)
    // 首选项「快捷添加」候选（已存在的 下载 / 桌面）：{ key, path, added }
    Q_PROPERTY(QVariantList isoQuickDirs READ isoQuickDirs NOTIFY isoScanDirsChanged)
    Q_PROPERTY(QString poolDefault READ poolDefault WRITE setPoolDefault NOTIFY poolDefaultChanged)
    Q_PROPERTY(QString consoleBackend READ consoleBackend WRITE setConsoleBackend NOTIFY consoleBackendChanged)
    Q_PROPERTY(QString viewerProgram READ viewerProgram WRITE setViewerProgram NOTIFY viewerProgramChanged)
    Q_PROPERTY(QString themeMode READ themeMode WRITE setThemeMode NOTIFY themeModeChanged)
    Q_PROPERTY(QString startupBehavior READ startupBehavior WRITE setStartupBehavior NOTIFY startupBehaviorChanged)
    Q_PROPERTY(QString downloadDir READ downloadDir WRITE setDownloadDir NOTIFY downloadDirChanged)

public:
    explicit SettingsController(AppConfig *config, QObject *parent = nullptr);

    bool available() const;

    bool confirmForceOff() const;
    void setConfirmForceOff(bool value);
    bool autoResumeSetup() const;
    void setAutoResumeSetup(bool value);
    bool autoOpenViewer() const;
    void setAutoOpenViewer(bool value);
    bool tabbedViewerMode() const;
    void setTabbedViewerMode(bool value);
    bool downloadAccelerate() const;
    void setDownloadAccelerate(bool value);
    QString isoDirectory() const;
    void setIsoDirectory(const QString &value);
    QStringList isoScanDirs() const;
    void setIsoScanDirs(const QStringList &value);
    QVariantList isoQuickDirs() const;
    QString poolDefault() const;
    void setPoolDefault(const QString &value);
    QString consoleBackend() const;
    void setConsoleBackend(const QString &value);
    QString viewerProgram() const;
    void setViewerProgram(const QString &value);
    QString themeMode() const;
    void setThemeMode(const QString &value);
    QString startupBehavior() const;
    void setStartupBehavior(const QString &value);
    QString downloadDir() const;
    void setDownloadDir(const QString &value);

    // 文本类设置保存：规范化/裁剪后写入并回读校验，返回是否真正生效（供首选项页状态提示）。
    Q_INVOKABLE bool applyIsoDirectory(const QString &directory);
    // 立即保存扫描目录列表（空列表=不扫描任何目录，不会回退默认目录）。
    Q_INVOKABLE bool applyIsoScanDirs(const QStringList &dirs);
    Q_INVOKABLE bool applyIsoScanDirsText(const QString &text);
    Q_INVOKABLE bool applyPoolDefault(const QString &pool);
    Q_INVOKABLE bool applyConsoleBackend(const QString &mode);
    Q_INVOKABLE bool applyViewerProgram(const QString &program);
    Q_INVOKABLE bool applyThemeMode(const QString &mode);
    Q_INVOKABLE bool applyStartupBehavior(const QString &mode);
    Q_INVOKABLE bool applyDownloadDir(const QString &directory);
    // 文件对话框起始目录：isoDirectory 有效则用它，否则回退文档目录/主目录（settingslogic::isoStartDir）。
    Q_INVOKABLE QString isoStartDir() const;

signals:
    void confirmForceOffChanged();
    void autoResumeSetupChanged();
    void autoOpenViewerChanged();
    void tabbedViewerModeChanged();
    void downloadAccelerateChanged();
    void isoDirectoryChanged();
    void isoScanDirsChanged();
    void poolDefaultChanged();
    void consoleBackendChanged();
    void viewerProgramChanged();
    void themeModeChanged();
    void startupBehaviorChanged();
    void downloadDirChanged();

private:
    AppConfig *m_config = nullptr;
};

#endif // KVM_ASSISTANT_VIEW_SETTINGSCONTROLLER_H
