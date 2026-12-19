#include "view/spicedisplayitem.h"

#include "view/spicedisplaysession.h"

#include <QColor>
#include <QImage>
#include <QPainter>
#include <QPen>

SpiceDisplayItem::SpiceDisplayItem(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setObjectName(QStringLiteral("spiceDisplayItem"));
    setAcceptedMouseButtons(Qt::AllButtons);
    setFlag(QQuickItem::ItemHasContents, true);
    setAntialiasing(false);
}

QObject *SpiceDisplayItem::session() const { return m_session; }

void SpiceDisplayItem::setSession(QObject *session)
{
    auto *next = qobject_cast<SpiceDisplaySession *>(session);
    if (m_session == next)
        return;
    m_session = next;
    connectSession();
    recomputeFrameRect();
    emit sessionChanged();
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

void SpiceDisplayItem::onFrameUpdated(const QRect &dirty)
{
    recomputeFrameRect();
    if (dirty.isEmpty() || m_frameRect.isEmpty()) {
        update();
        return;
    }
    const QSize guest = m_session ? m_session->frameSize() : QSize();
    if (!guest.isValid() || guest.width() <= 0 || guest.height() <= 0) {
        update();
        return;
    }
    const qreal sx = m_frameRect.width() / qreal(guest.width());
    const qreal sy = m_frameRect.height() / qreal(guest.height());
    const QRectF mapped(m_frameRect.left() + dirty.left() * sx,
                        m_frameRect.top() + dirty.top() * sy,
                        dirty.width() * sx, dirty.height() * sy);
    update(mapped.adjusted(-2, -2, 2, 2).toAlignedRect());
}

void SpiceDisplayItem::onDisplayChanged()
{
    recomputeFrameRect();
    emit displayChanged();
    update();
}

void SpiceDisplayItem::paint(QPainter *painter)
{
    painter->fillRect(boundingRect(), QColor(QStringLiteral("#12181f")));
    const QImage frame = m_session ? m_session->frame() : QImage();
    if (frame.isNull() || m_frameRect.isEmpty())
        return;

    painter->setRenderHint(QPainter::SmoothPixmapTransform, m_zoom != 1.0);
    painter->drawImage(m_frameRect, frame);

    const QRect cursor = m_session->cursorRect();
    if (cursor.isEmpty() || !m_frameRect.isValid())
        return;
    const qreal sx = m_frameRect.width() / qreal(qMax(1, frame.width()));
    const qreal sy = m_frameRect.height() / qreal(qMax(1, frame.height()));
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(255, 90, 90, 170));
    painter->drawRect(QRectF(m_frameRect.left() + cursor.left() * sx,
                             m_frameRect.top() + cursor.top() * sy,
                             qMax(2.0, cursor.width() * sx),
                             qMax(2.0, cursor.height() * sy)));
}
