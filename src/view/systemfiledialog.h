#ifndef KVM_ASSISTANT_VIEW_SYSTEMFILEDIALOG_H
#define KVM_ASSISTANT_VIEW_SYSTEMFILEDIALOG_H

// deepin 系统文件选择器客户端（com.deepin.filemanager.filedialog / dde-file-dialog）。
// 设置页「浏览本地文件…」不再自绘文件浏览器：通过系统会话总线调用文件管理器原生对话框，
// 只传入标题、起始目录、*.iso 过滤器，返回用户选中的本地绝对路径。
// 服务不可用/DBus 调用失败时通过 failed() 给出可操作错误，QML 回退到页内错误提示。
//
// deepin 25 / DFM 6.6.7 实测（与平台主题 QDeepinFileDialogHelper 逐条比对确认）：
// 2.0.15/2.0.16 的「先切目录、等 directoryChanged（或看门狗）再下发模式、show 后重申、
// setLabelText 改按钮文案」全部会丢掉底部「取消 / 打开」操作栏，窗口退化为
// 文件管理器浏览形态。正确做法是紧跟 createDialog、show 之前一次性下发
// filter → setOptions → setWindowTitle → viewMode → setFileMode → acceptMode →
// [nameFilters] → directoryUrl，然后 show + winId；之后除心跳外不再发任何调用。

#include <QObject>
#include <QString>
#include <QStringList>

class QDBusInterface;
class QTimer;

class SystemFileDialog : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
public:
    explicit SystemFileDialog(QObject *parent = nullptr);
    ~SystemFileDialog() override;

    bool busy() const { return m_busy; }

    // 默认 com.deepin.filemanager.filedialog；测试可替换为不存在的服务验证失败回退。
    void setServiceName(const QString &serviceName);
    QString serviceName() const { return m_serviceName; }

    // 打开系统文件选择对话框（选择已存在文件，默认 ISO 过滤器）。
    // 返回 false 表示未能发起（同时会发出 failed()）。
    bool open(const QString &title, const QString &startDir,
              const QStringList &nameFilters, const QString &selectedPath = QString());
    // 打开系统目录选择对话框（deepin 文件管理器，Directory 模式，不显示「格式」过滤器）。
    bool openDirectory(const QString &title, const QString &startDir,
                       const QString &selectedPath = QString());
    // 主动取消当前对话框（关闭原生窗口并发出 cancelled()）。
    void close();

signals:
    void fileSelected(const QString &path);
    void directorySelected(const QString &path);
    void cancelled();
    void failed(const QString &message);
    void busyChanged();

private slots:
    void onAccepted();
    void onRejected();
    void onServiceDestroyed();
    void onHeartbeat();

private:
    enum class Mode { ExistingFile, Directory };

    bool beginOpen(const QString &title, const QString &startDir,
                   const QString &selectedPath, Mode mode, const QStringList &nameFilters);
    void cleanup(bool notify = true);
    void fail(const QString &message);
    void startHeartbeat();
    bool callOk(const QString &method, const QVariant &arg, QString *error);
    static QString errorOf(const QDBusInterface *iface, const QString &fallback);

    QString m_serviceName;
    QString m_dialogPath;
    QDBusInterface *m_manager = nullptr;
    QDBusInterface *m_dialog = nullptr;
    QTimer *m_heartbeat = nullptr;
    Mode m_mode = Mode::ExistingFile;
    QStringList m_nameFilters;
    QString m_pendingSelectedPath;
    bool m_busy = false;
};

#endif // KVM_ASSISTANT_VIEW_SYSTEMFILEDIALOG_H
