#ifndef KVM_ASSISTANT_VIEW_SPICEDISPLAYITEM_H
#define KVM_ASSISTANT_VIEW_SPICEDISPLAYITEM_H

// 2.0.0 P6：QQuickPaintedItem 画布（P0-S1 实测 1080p 365fps 路线）。
// 只负责把 SpiceDisplaySession 的 QImage 帧按 KeepAspectRatio 绘制到 Qt Quick 场景，
// 不依赖 QWidget / spice-glib；输入事件由 QML 转成 guest 坐标后转发给会话。
#include <QObject>
#include <QPointF>
#include <QQuickPaintedItem>
#include <QRectF>

class SpiceDisplaySession;

class SpiceDisplayItem : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(QObject *session READ session WRITE setSession NOTIFY sessionChanged)
    Q_PROPERTY(qreal zoom READ zoom WRITE setZoom NOTIFY zoomChanged)
    Q_PROPERTY(bool fitToView READ fitToView WRITE setFitToView NOTIFY fitToViewChanged)
    Q_PROPERTY(QRectF frameRect READ frameRect NOTIFY frameRectChanged)

public:
    explicit SpiceDisplayItem(QQuickItem *parent = nullptr);

    QObject *session() const;
    void setSession(QObject *session);
    qreal zoom() const;
    void setZoom(qreal zoom);
    bool fitToView() const;
    void setFitToView(bool fit);
    QRectF frameRect() const;

    void paint(QPainter *painter) override;

    Q_INVOKABLE QPointF mapToFrame(QPointF pos) const;
    Q_INVOKABLE void sendMouseAt(QPointF pos, int buttons, int action);
    Q_INVOKABLE void sendWheelAt(QPointF pos, int delta);
    Q_INVOKABLE void sendKey(int key, bool pressed);
    Q_INVOKABLE void sendCtrlAltDel();
    Q_INVOKABLE QString screenshot(const QString &path);
    Q_INVOKABLE bool applyMonitorConfig(int width, int height);
    Q_INVOKABLE void setPreferredDisplaySize(int width, int height);

signals:
    void sessionChanged();
    void zoomChanged();
    void fitToViewChanged();
    void frameRectChanged();
    void displayChanged();

private slots:
    void onFrameUpdated(const QRect &dirty);
    void onDisplayChanged();
    void onSessionDestroyed();

private:
    void connectSession();
    void recomputeFrameRect();

    SpiceDisplaySession *m_session = nullptr;
    qreal m_zoom = 1.0;
    bool m_fitToView = true;
    QRectF m_frameRect;
};

#endif // KVM_ASSISTANT_VIEW_SPICEDISPLAYITEM_H
