#ifndef KVM_ASSISTANT_VIEW_SPICEDISPLAYSESSION_H
#define KVM_ASSISTANT_VIEW_SPICEDISPLAYSESSION_H

// 2.0.0 P6：单虚拟机 SPICE 显示会话（从 src/console/spicedisplay.cpp 拆出的非 Widget 版本）。
// 只负责会话建立/帧缓冲/远端光标/输入转发，不碰虚拟机电源；glib/spice 类型全部藏在 .cpp 的 pImpl，
// 避免 signals 宏冲突与依赖扩散。构建环境缺少 spice-client-glib-2.0 时自动降级为可编译的
// 提示模式（连接返回明确错误，测试钩子仍可注入帧/状态，保证 QML 控制台对象树可离屏验证）。
// 依据：实施计划 P6、【方案】§8.2、P0-S1 帧率结论（QQuickPaintedItem 起步）。

#include <QImage>
#include <QObject>
#include <QRect>
#include <QSize>
#include <QString>

class SpiceDisplaySession : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool connected READ isConnected NOTIFY connectedChanged)
    Q_PROPERTY(QString peer READ peer NOTIFY connectedChanged)
    Q_PROPERTY(QSize frameSize READ frameSize NOTIFY frameSizeChanged)
    Q_PROPERTY(QString stats READ stats NOTIFY statsChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY connectedChanged)
    Q_PROPERTY(bool active READ isActive WRITE setActive NOTIFY activeChanged)

public:
    explicit SpiceDisplaySession(QObject *parent = nullptr);
    ~SpiceDisplaySession() override;

    bool isConnected() const;
    QString peer() const;
    QSize frameSize() const;
    QString stats() const;
    QString lastError() const;
    bool isActive() const;
    void setActive(bool active);

    // 当前帧（QQuickPaintedItem 用）；调用方只读取，不持有扫描线。
    QImage frame() const;
    QRect cursorRect() const;

    // 返回空串表示已发起连接；非空为面向用户的中文原因（不打印密码）。
    Q_INVOKABLE QString connectTo(const QString &host, const QString &port,
                                  const QString &password = QString());
    Q_INVOKABLE void disconnect();
    // 键盘/鼠标输入（坐标已由 QQuickPaintedItem 从视图映射到 guest 帧）。
    Q_INVOKABLE void sendKey(int key, bool pressed);
    Q_INVOKABLE void sendMouse(int x, int y, int buttons, int action);
    Q_INVOKABLE void sendCtrlAltDel();
    // 保存到指定路径；path 为空时返回明确原因。
    Q_INVOKABLE QString requestScreenshot(const QString &path);

    // 测试/离线钩子（不等价于真实连接**：只注入展示与状态）。
    void applyFrameForTest(const QImage &image, const QRect &dirty, const QSize &guestSize);
    void setConnectedForTest(bool connected, const QString &message);

signals:
    void connectedChanged(bool connected, const QString &message);
    void frameSizeChanged(QSize size);
    void frameUpdated(QRect dirty);              // guest 坐标脏矩形
    void cursorChanged(QRect rect);              // guest 坐标光标矩形（空=隐藏）
    void statsChanged(const QString &stats);
    void activeChanged(bool active);

private:
    struct Private;
    Private *d = nullptr;
};

#endif // KVM_ASSISTANT_VIEW_SPICEDISPLAYSESSION_H
