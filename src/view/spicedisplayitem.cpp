#include "view/spicedisplayitem.h"

#include "console/spiceframe.h"
#include "view/spicedisplaysession.h"

#include <QColor>
#include <QImage>
#include <QPainter>
#include <QPen>
#include <QQuickWindow>
#include <QtMath>

SpiceDisplayItem::SpiceDisplayItem(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setObjectName(QStringLiteral("spiceDisplayItem"));
    setAcceptedMouseButtons(Qt::AllButtons);
    setFlag(QQuickItem::ItemHasContents, true);
    // 外部 virt-viewer 用 GPU 纹理缩放；QQuickPaintedItem 默认离屏 QImage 画布
    // 在缩放后会被平滑过滤成偏软的画面。改用 FBO 画布 + mipmap，按设备像素比渲染，
    // 使内嵌控制台的清晰度接近外部查看器。
    setRenderTarget(QQuickPaintedItem::FramebufferObject);
    setMipmap(true);
    setAntialiasing(true);
}

QObject *SpiceDisplayItem::session() const { return m_session; }

void SpiceDisplayItem::setSession(QObject *session)
{
    auto *next = qobject_cast<SpiceDisplaySession *>(session);
    if (m_session == next)
        return;
    if (m_session) {
        // disconnect 到 this 的信号后逐条连接，避免旧会话的 destroyed 回调把新会话指针清空。
        disconnect(m_session, nullptr, this, nullptr);
    }
    m_session = next;
    if (m_session) {
        connect(m_session, &QObject::destroyed,
                this, &SpiceDisplayItem::onSessionDestroyed);
        connectSession();
    }
    recomputeFrameRect();
    emit sessionChanged();
    emit displayChanged();
    update();
}

void SpiceDisplayItem::onSessionDestroyed()
{
    // 会话可能先于 QML 绑定刷新被 deleteLater() 析构，立即清空裸指针避免悬垂访问；
    // 不在此处发 sessionChanged，避免与 ConsoleCtl.sessionsChanged 绑定重复求值。
    m_session = nullptr;
    recomputeFrameRect();
    emit displayChanged();
    update();
}

qreal SpiceDisplayItem::zoom() const { return m_zoom; }

void SpiceDisplayItem::setZoom(qreal zoom)
{
    const qreal next = qBound(0.25, zoom, 4.0);
    if (qFuzzyCompare(m_zoom, next))
        return;
    m_zoom = next;
    recomputeFrameRect();
    emit zoomChanged();
    emit displayChanged();
    update();
}

bool SpiceDisplayItem::fitToView() const { return m_fitToView; }

void SpiceDisplayItem::setFitToView(bool fit)
{
    if (m_fitToView == fit)
        return;
    m_fitToView = fit;
    recomputeFrameRect();
    emit fitToViewChanged();
    emit displayChanged();
    update();
}

QRectF SpiceDisplayItem::frameRect() const { return m_frameRect; }

void SpiceDisplayItem::connectSession()
{
    if (!m_session)
        return;
    connect(m_session, &SpiceDisplaySession::frameUpdated,
            this, &SpiceDisplayItem::onFrameUpdated);
    connect(m_session, &SpiceDisplaySession::frameSizeChanged,
            this, &SpiceDisplayItem::onDisplayChanged);
    connect(m_session, &SpiceDisplaySession::connectedChanged,
            this, &SpiceDisplayItem::onDisplayChanged);
    connect(m_session, &SpiceDisplaySession::cursorChanged,
            this, &SpiceDisplayItem::onDisplayChanged);
}

void SpiceDisplayItem::recomputeFrameRect()
{
    const QImage frame = m_session ? m_session->frame() : QImage();
    if (frame.isNull() || frame.width() <= 0 || frame.height() <= 0 || width() <= 0
        || height() <= 0) {
        m_frameRect = QRectF();
        emit frameRectChanged();
        return;
    }

    const qreal base = m_fitToView
                           ? qMin(width() / qreal(frame.width()),
                                  height() / qreal(frame.height()))
                           : 1.0;
    const qreal scale = base * m_zoom;
    const qreal drawW = frame.width() * scale;
    const qreal drawH = frame.height() * scale;
    m_frameRect = QRectF((width() - drawW) / 2.0, (height() - drawH) / 2.0, drawW, drawH);
    emit frameRectChanged();
}

QPointF SpiceDisplayItem::mapToFrame(QPointF pos) const
{
    if (m_frameRect.isEmpty() || !m_session)
        return QPointF(0, 0);
    const QSize guest = m_session->frameSize();
    if (!guest.isValid() || guest.width() <= 0 || guest.height() <= 0)
        return QPointF(0, 0);
    const qreal scale = m_frameRect.width() / qreal(guest.width());
    if (scale <= 0)
        return QPointF(0, 0);
    return QPointF(qBound(qreal(0), (pos.x() - m_frameRect.left()) / scale,
                          qreal(guest.width() - 1)),
                   qBound(qreal(0), (pos.y() - m_frameRect.top()) / scale,
                          qreal(guest.height() - 1)));
}

void SpiceDisplayItem::sendMouseAt(QPointF pos, int buttons, int action)
{
    if (!m_session)
        return;
    const QPointF guest = mapToFrame(pos);
    m_session->sendMouse(static_cast<int>(guest.x()), static_cast<int>(guest.y()),
                         buttons, action);
}

void SpiceDisplayItem::sendWheelAt(QPointF pos, int delta)
{
    if (!m_session)
        return;
    const QPointF guest = mapToFrame(pos);
    m_session->sendMouseWheel(static_cast<int>(guest.x()), static_cast<int>(guest.y()), delta);
}

void SpiceDisplayItem::sendKey(int key, bool pressed)
{
    if (m_session)
        m_session->sendKey(key, pressed);
}

void SpiceDisplayItem::sendCtrlAltDel()
{
    if (m_session)
        m_session->sendCtrlAltDel();
}

QString SpiceDisplayItem::screenshot(const QString &path)
{
    if (!m_session)
        return QStringLiteral("SPICE 显示会话不可用");
    return m_session->requestScreenshot(path);
}

bool SpiceDisplayItem::applyMonitorConfig(int width, int height)
{
    if (!m_session)
        return false;
    return m_session->applyMonitorConfig(width, height);
}

void SpiceDisplayItem::setPreferredDisplaySize(int width, int height)
{
    if (m_session)
        m_session->setPreferredDisplaySize(width, height);
}

void SpiceDisplayItem::onFrameUpdated(const QRect &dirty)
{
    Q_UNUSED(dirty);
    // QQuickPaintedItem 的部分更新会把绘制裁剪到脏矩形，背景/帧外区域无法重绘，
    // 因此每帧都整幅重绘，保证透明/背景区域稳定。
    recomputeFrameRect();
    update();
}

void SpiceDisplayItem::onDisplayChanged()
{
    recomputeFrameRect();
    emit displayChanged();
    update();
}

void SpiceDisplayItem::paint(QPainter *painter)
{
    const QImage frame = m_session ? m_session->frame() : QImage();
    if (frame.isNull() || m_frameRect.isEmpty())
        return;

    // 有真实帧时才铺深色衬底（无帧时保持透明，露出 QML 设计稿壁纸/占位卡）。
    painter->fillRect(QRectF(0, 0, width(), height()), QColor(QStringLiteral("#12181f")));
    // 缩放采样策略：
    // - 放大（窗口大于客户机帧，BIOS/GRUB/启动画面常为 640×480 或 1024×768）时用最近邻，
    //   否则平滑插值会把小字号笔画抹糊，GRUB 中文菜单完全无法辨认；
    // - 缩小（窗口小于客户机帧）时用平滑采样，避免锯齿/摩尔纹；
    // - 1:1 时取整避免半像素导致的整体发虚。
    const QRectF fitRect = m_frameRect;
    const bool enlarged = console::spiceframe::useNearestFilter(
        frame.width(), frame.height(), qRound(fitRect.width()), qRound(fitRect.height()));
    painter->setRenderHint(QPainter::SmoothPixmapTransform, !enlarged);
    QRectF drawRect = qFuzzyCompare(m_zoom, 1.0)
                      && qFuzzyCompare(m_frameRect.width(), qreal(frame.width()))
                      && qFuzzyCompare(m_frameRect.height(), qreal(frame.height()))
                      ? QRectF(qRound(m_frameRect.left()), qRound(m_frameRect.top()),
                               frame.width(), frame.height())
                      : m_frameRect;
    if (enlarged) {
        // 最近邻放大时把目标矩形对齐到设备像素网格（高 DPI 缩放时逻辑像素不是整数），
        // 避免分数偏移造成的边缘半像素发虚与像素宽度不均。
        const qreal dpr = window() ? window()->devicePixelRatio() : 1.0;
        const qreal d = dpr > 0.0 ? dpr : 1.0;
        const qreal leftPx = qRound(drawRect.left() * d);
        const qreal topPx = qRound(drawRect.top() * d);
        const qreal rightPx = qRound((drawRect.left() + drawRect.width()) * d);
        const qreal bottomPx = qRound((drawRect.top() + drawRect.height()) * d);
        drawRect = QRectF(leftPx / d, topPx / d,
                          (rightPx - leftPx) / d, (bottomPx - topPx) / d);
    }
    painter->drawImage(drawRect, frame);

    const QImage cursor = m_session->cursorVisible() ? m_session->cursorImage() : QImage();
    if (cursor.isNull())
        return;
    const qreal sx = drawRect.width() / qreal(qMax(1, frame.width()));
    const qreal sy = drawRect.height() / qreal(qMax(1, frame.height()));
    const QPoint pos = m_session->cursorPosition();
    const QPoint hot = m_session->cursorHotSpot();
    const QRectF target(drawRect.left() + (pos.x() - hot.x()) * sx,
                        drawRect.top() + (pos.y() - hot.y()) * sy,
                        cursor.width() * sx, cursor.height() * sy);
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter->drawImage(target, cursor);
}
