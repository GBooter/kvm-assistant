#ifdef KVM_HAVE_SPICE_GLIB
// glib/spice 头必须最先包含，再 undef signals，最后包含 Qt 头（否则 signals 宏冲突）。
#include <glib.h>
#include <spice-client.h>
#include <spice-session.h>
#include <spice-channel.h>
#include <channel-display.h>
#include <channel-inputs.h>
#include <channel-cursor.h>
#undef signals
#endif

#include "view/spicedisplaysession.h"

#include "console/glibeventbridge.h"
#include "console/spiceframe.h"

#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QRect>
#include <QSize>
#include <QString>

#include <cstring>

namespace {

#ifdef KVM_HAVE_SPICE_GLIB
guint qtKeyToScancode(int key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        return static_cast<guint>(0x1e + (key - Qt::Key_A));
    if (key >= Qt::Key_0 && key <= Qt::Key_9)
        return key == Qt::Key_0 ? 0x0b : static_cast<guint>(0x02 + (key - Qt::Key_1));
    switch (key) {
    case Qt::Key_Escape: return 0x01;
    case Qt::Key_Backspace: return 0x0e;
    case Qt::Key_Tab: return 0x0f;
    case Qt::Key_Enter:
    case Qt::Key_Return: return 0x1c;
    case Qt::Key_Control: return 0x1d;
    case Qt::Key_Shift: return 0x2a;
    case Qt::Key_Alt: return 0x38;
    case Qt::Key_Space: return 0x39;
    case Qt::Key_CapsLock: return 0x3a;
    case Qt::Key_F1: return 0x3b;
    case Qt::Key_F2: return 0x3c;
    case Qt::Key_F3: return 0x3d;
    case Qt::Key_F4: return 0x3e;
    case Qt::Key_F5: return 0x3f;
    case Qt::Key_F6: return 0x40;
    case Qt::Key_F7: return 0x41;
    case Qt::Key_F8: return 0x42;
    case Qt::Key_F9: return 0x43;
    case Qt::Key_F10: return 0x44;
    case Qt::Key_F11: return 0x57;
    case Qt::Key_F12: return 0x58;
    case Qt::Key_Delete: return 0x53;
    case Qt::Key_Insert: return 0x52;
    case Qt::Key_Home: return 0x47;
    case Qt::Key_End: return 0x4f;
    case Qt::Key_PageUp: return 0x49;
    case Qt::Key_PageDown: return 0x51;
    case Qt::Key_Left: return 0x4b;
    case Qt::Key_Right: return 0x4d;
    case Qt::Key_Up: return 0x48;
    case Qt::Key_Down: return 0x50;
    case Qt::Key_Minus: return 0x0c;
    case Qt::Key_Equal: return 0x0d;
    case Qt::Key_BracketLeft: return 0x1a;
    case Qt::Key_BracketRight: return 0x1b;
    case Qt::Key_Semicolon: return 0x27;
    case Qt::Key_Apostrophe: return 0x28;
    case Qt::Key_Comma: return 0x33;
    case Qt::Key_Period: return 0x34;
    case Qt::Key_Slash: return 0x35;
    case Qt::Key_Backslash: return 0x2b;
    default: return 0;
    }
}

gint qtMouseButtonToSpice(int buttons)
{
    const Qt::MouseButtons pressed = Qt::MouseButtons(buttons);
    if (pressed & Qt::LeftButton)   return SPICE_MOUSE_BUTTON_LEFT;
    if (pressed & Qt::MiddleButton) return SPICE_MOUSE_BUTTON_MIDDLE;
    if (pressed & Qt::RightButton)  return SPICE_MOUSE_BUTTON_RIGHT;
    return SPICE_MOUSE_BUTTON_LEFT;
}

gint qtMouseButtonsToMask(int buttons)
{
    const Qt::MouseButtons pressed = Qt::MouseButtons(buttons);
    gint mask = 0;
    if (pressed & Qt::LeftButton)   mask |= SPICE_MOUSE_BUTTON_MASK_LEFT;
    if (pressed & Qt::MiddleButton) mask |= SPICE_MOUSE_BUTTON_MASK_MIDDLE;
    if (pressed & Qt::RightButton)  mask |= SPICE_MOUSE_BUTTON_MASK_RIGHT;
    return mask;
}

QImage::Format qtFormatForSpice(int spiceFormat)
{
    switch (spiceFormat) {
    case 32: return QImage::Format_RGB32;   // SPICE_SURFACE_FMT_32_xRGB
    case 96: return QImage::Format_ARGB32;  // SPICE_SURFACE_FMT_32_ARGB
    case 80: return QImage::Format_RGB16;   // SPICE_SURFACE_FMT_16_565
    default: return QImage::Format_Invalid;
    }
}
#endif

} // namespace

struct SpiceDisplaySession::Private {
    SpiceDisplaySession *self = nullptr;
    console::GLibEventBridge *bridge = nullptr;

#ifdef KVM_HAVE_SPICE_GLIB
    SpiceSession *session = nullptr;
    SpiceChannel *inputs = nullptr;
    SpiceChannel *cursorChannel = nullptr;
    unsigned char *primary = nullptr;   // 指向 spice 共享内存，不负责释放
    int width = 0;
    int height = 0;
    int stride = 0;
    int spiceFormat = -1;
#endif

    QImage frame;
    QRect cursor;
    bool connected = false;
    bool active = true;
    QString peer;
    QString lastError;
    QString stats;
    int inputEvents = 0;
    int invalidateCount = 0;

#ifdef KVM_HAVE_SPICE_GLIB
    static void onChannelEvent(SpiceChannel *, SpiceChannelEvent event, gpointer data)
    {
        auto *p = static_cast<Private *>(data);
        if (event != SPICE_CHANNEL_ERROR_CONNECT && event != SPICE_CHANNEL_ERROR_AUTH)
            return;
        const QString message = event == SPICE_CHANNEL_ERROR_AUTH
                                    ? QStringLiteral("SPICE 认证失败")
                                    : QStringLiteral("SPICE 连接错误");
        p->connected = false;
        p->lastError = message;
        emit p->self->connectedChanged(false, message);
    }

    static void onChannelNew(SpiceSession *, SpiceChannel *channel, gpointer data)
    {
        auto *p = static_cast<Private *>(data);
        gint type = SPICE_CHANNEL_NONE;
        g_object_get(channel, "channel-type", &type, nullptr);
        // 阶段 1 实证：channel-new 后必须显式 connect，否则 display/inputs 信号不触发。
        spice_channel_connect(channel);
        g_signal_connect(channel, "channel-event", G_CALLBACK(onChannelEvent), p);
        switch (type) {
        case SPICE_CHANNEL_DISPLAY:
            g_signal_connect(channel, "display-primary-create",
                             G_CALLBACK(onPrimaryCreate), p);
            g_signal_connect(channel, "display-invalidate", G_CALLBACK(onInvalidate), p);
            g_signal_connect(channel, "display-primary-destroy",
                             G_CALLBACK(onPrimaryDestroy), p);
            break;
        case SPICE_CHANNEL_INPUTS:
            p->inputs = channel;
            break;
        case SPICE_CHANNEL_CURSOR:
            p->cursorChannel = channel;
            g_signal_connect(channel, "cursor-set", G_CALLBACK(onCursorSet), p);
            g_signal_connect(channel, "cursor-move", G_CALLBACK(onCursorMove), p);
            g_signal_connect(channel, "cursor-hide", G_CALLBACK(onCursorHide), p);
            break;
        default:
            break;
        }
    }

    static void onChannelDestroy(SpiceSession *, SpiceChannel *channel, gpointer data)
    {
        auto *p = static_cast<Private *>(data);
        gint type = SPICE_CHANNEL_NONE;
        g_object_get(channel, "channel-type", &type, nullptr);
        if (type == SPICE_CHANNEL_INPUTS && p->inputs == channel)
            p->inputs = nullptr;
        if (type == SPICE_CHANNEL_CURSOR && p->cursorChannel == channel)
            p->cursorChannel = nullptr;
    }

    static void onPrimaryCreate(SpiceChannel *, gint format, gint width, gint height,
                                gint stride, gint, gpointer data, gpointer userData)
    {
        auto *p = static_cast<Private *>(userData);
        p->spiceFormat = format;
        p->width = width;
        p->height = height;
        p->stride = stride;
        p->primary = static_cast<unsigned char *>(data);
        const QImage::Format imageFormat = qtFormatForSpice(format);
        p->frame = imageFormat == QImage::Format_Invalid
                       ? QImage() : QImage(width, height, imageFormat);
        if (!p->frame.isNull())
            p->frame.fill(Qt::black);
        p->connected = true;
        p->lastError.clear();
        p->stats = QStringLiteral("primary %1x%2 stride=%3 fmt=%4")
                       .arg(width).arg(height).arg(stride).arg(format);
        emit p->self->connectedChanged(true, QStringLiteral("已连接"));
        emit p->self->frameSizeChanged(QSize(width, height));
        emit p->self->statsChanged(p->stats);
        emit p->self->frameUpdated(QRect(0, 0, width, height));
    }

    static void onInvalidate(SpiceChannel *, gint x, gint y, gint w, gint h, gpointer userData)
    {
        auto *p = static_cast<Private *>(userData);
        ++p->invalidateCount;
        if (!p->primary || p->frame.isNull())
            return;
        const QRect dirty = console::spiceframe::clampDirtyRect(x, y, w, h, p->width, p->height);
        if (dirty.isEmpty())
            return;
        if (!p->active) {
            // 非当前标签降频：只记数，不拷贝帧；重新激活时发全量帧更新。
            return;
        }
        const int bpp = console::spiceframe::bytesPerPixel(p->spiceFormat);
        const int count = console::spiceframe::rowCopyBytes(dirty.width(), bpp);
        if (count <= 0)
            return;
        for (int row = dirty.top(); row < dirty.bottom(); ++row) {
            std::memcpy(p->frame.scanLine(row) + dirty.left() * bpp,
                        p->primary + row * p->stride + dirty.left() * bpp,
                        static_cast<size_t>(count));
        }
        ++p->invalidateCount;
        emit p->self->frameUpdated(dirty);
    }

    static void onPrimaryDestroy(SpiceChannel *, gpointer userData)
    {
        auto *p = static_cast<Private *>(userData);
        p->primary = nullptr;
        p->frame = QImage();
        p->connected = false;
        p->lastError = QStringLiteral("显示已断开");
        emit p->self->connectedChanged(false, p->lastError);
        emit p->self->frameUpdated(QRect());
    }

    static void onCursorSet(SpiceChannel *, gint width, gint height,
                            gint hotX, gint hotY, gpointer, gpointer userData)
    {
        auto *p = static_cast<Private *>(userData);
        // 光标矩形以 guest 坐标承载，热点信息仅用于诊断展示（简化叠绘）。
        p->cursor = QRect(hotX, hotY, qMax(1, width), qMax(1, height));
        emit p->self->cursorChanged(p->cursor);
    }

    static void onCursorMove(SpiceChannel *, gint x, gint y, gpointer userData)
    {
        auto *p = static_cast<Private *>(userData);
        p->cursor.moveTo(x, y);
        emit p->self->cursorChanged(p->cursor);
    }

    static void onCursorHide(SpiceChannel *, gpointer userData)
    {
        auto *p = static_cast<Private *>(userData);
        p->cursor = QRect();
        emit p->self->cursorChanged(QRect());
    }
#endif
};

SpiceDisplaySession::SpiceDisplaySession(QObject *parent)
    : QObject(parent)
    , d(new Private)
{
    d->self = this;
    setObjectName(QStringLiteral("spiceDisplaySession"));
#ifdef KVM_HAVE_SPICE_GLIB
    d->bridge = console::GLibEventBridge::instance();
    d->bridge->start();
#endif
}

SpiceDisplaySession::~SpiceDisplaySession()
{
    disconnect();
#ifdef KVM_HAVE_SPICE_GLIB
    if (d->bridge) {
        d->bridge->stop();
        d->bridge = nullptr;
    }
#endif
    delete d;
    d = nullptr;
}

bool SpiceDisplaySession::isConnected() const { return d->connected; }
QString SpiceDisplaySession::peer() const { return d->peer; }
QSize SpiceDisplaySession::frameSize() const { return d->frame.size(); }
QString SpiceDisplaySession::stats() const { return d->stats; }
QString SpiceDisplaySession::lastError() const { return d->lastError; }
bool SpiceDisplaySession::isActive() const { return d->active; }
QImage SpiceDisplaySession::frame() const { return d->frame; }
QRect SpiceDisplaySession::cursorRect() const { return d->cursor; }

void SpiceDisplaySession::setActive(bool active)
{
    if (d->active == active)
        return;
    d->active = active;
    emit activeChanged(active);
    if (active && !d->frame.isNull())
        emit frameUpdated(QRect(0, 0, d->frame.width(), d->frame.height()));
}

QString SpiceDisplaySession::connectTo(const QString &host, const QString &port,
                                       const QString &password)
{
    disconnect();
    const QString trimmedHost = host.trimmed();
    const QString trimmedPort = port.trimmed();
    if (trimmedHost.isEmpty() || trimmedPort.isEmpty())
        return QStringLiteral("SPICE 端点为空");
#ifndef KVM_HAVE_SPICE_GLIB
    d->lastError = QStringLiteral("SPICE 显示模块未编译（缺少 spice-client-glib-2.0），"
                                  "可改用外部 virt-viewer 显示");
    emit connectedChanged(false, d->lastError);
    return d->lastError;
#else
    d->session = spice_session_new();
    // 阶段 1 实证：host/port/password 均为 gchar* 属性，port 传 int 会段错误。
    const QByteArray hostBytes = trimmedHost.toUtf8();
    const QByteArray portBytes = trimmedPort.toUtf8();
    g_object_set(d->session, "host", hostBytes.constData(),
                 "port", portBytes.constData(), nullptr);
    if (!password.isEmpty()) {
        const QByteArray passBytes = password.toUtf8();
        g_object_set(d->session, "password", passBytes.constData(), nullptr);
    }
    g_signal_connect(d->session, "channel-new", G_CALLBACK(Private::onChannelNew), d);
    g_signal_connect(d->session, "channel-destroy", G_CALLBACK(Private::onChannelDestroy), d);

    d->peer = QStringLiteral("%1:%2").arg(trimmedHost, trimmedPort);
    d->lastError.clear();
    if (spice_session_connect(d->session) == FALSE) {
        d->lastError = QStringLiteral("spice_session_connect 失败");
        disconnect();
        emit connectedChanged(false, d->lastError);
        return d->lastError;
    }
    return QString();
#endif
}

void SpiceDisplaySession::disconnect()
{
#ifdef KVM_HAVE_SPICE_GLIB
    if (d->session) {
        spice_session_disconnect(d->session);
        g_object_unref(d->session);
        d->session = nullptr;
    }
    d->inputs = nullptr;
    d->cursorChannel = nullptr;
    d->primary = nullptr;
    d->width = 0;
    d->height = 0;
    d->stride = 0;
    d->spiceFormat = -1;
#endif
    d->frame = QImage();
    d->cursor = QRect();
    d->connected = false;
    if (!d->peer.isEmpty()) {
        emit connectedChanged(false, QStringLiteral("已断开 %1").arg(d->peer));
        d->peer.clear();
    }
    emit frameUpdated(QRect());
}

void SpiceDisplaySession::sendKey(int key, bool pressed)
{
#ifdef KVM_HAVE_SPICE_GLIB
    if (!d->inputs)
        return;
    const guint scancode = qtKeyToScancode(key);
    if (!scancode)
        return;
    if (pressed)
        spice_inputs_channel_key_press(SPICE_INPUTS_CHANNEL(d->inputs), scancode);
    else
        spice_inputs_channel_key_release(SPICE_INPUTS_CHANNEL(d->inputs), scancode);
    ++d->inputEvents;
#else
    Q_UNUSED(key);
    Q_UNUSED(pressed);
#endif
}

void SpiceDisplaySession::sendMouse(int x, int y, int buttons, int action)
{
#ifdef KVM_HAVE_SPICE_GLIB
    if (!d->inputs)
        return;
    auto *inputs = SPICE_INPUTS_CHANNEL(d->inputs);
    const gint mask = qtMouseButtonsToMask(buttons);
    if (action == 0) {
        spice_inputs_channel_motion(inputs, x, y, mask);
        return;
    }
    if (action == 1)
        spice_inputs_channel_button_press(inputs, qtMouseButtonToSpice(buttons), mask);
    else if (action == 2)
        spice_inputs_channel_button_release(inputs, qtMouseButtonToSpice(buttons), mask);
    else
        return;
    ++d->inputEvents;
#else
    Q_UNUSED(x); Q_UNUSED(y); Q_UNUSED(buttons); Q_UNUSED(action);
#endif
}

void SpiceDisplaySession::sendCtrlAltDel()
{
#ifdef KVM_HAVE_SPICE_GLIB
    if (!d->inputs)
        return;
    constexpr guint ctrl = 0x1d, alt = 0x38, del = 0x53;
    auto *inputs = SPICE_INPUTS_CHANNEL(d->inputs);
    spice_inputs_channel_key_press(inputs, ctrl);
    spice_inputs_channel_key_press(inputs, alt);
    spice_inputs_channel_key_press_and_release(inputs, del);
    spice_inputs_channel_key_release(inputs, alt);
    spice_inputs_channel_key_release(inputs, ctrl);
    ++d->inputEvents;
#endif
    d->stats = QStringLiteral("Ctrl+Alt+Del 已发送 · 输入事件 %1").arg(d->inputEvents);
    emit statsChanged(d->stats);
}

QString SpiceDisplaySession::requestScreenshot(const QString &path)
{
    if (path.trimmed().isEmpty())
        return QStringLiteral("请选择截图保存路径");
    if (d->frame.isNull())
        return QStringLiteral("没有可保存的 SPICE 画面");
    const QString absolute = QFileInfo(path.trimmed()).absoluteFilePath();
    QDir().mkpath(QFileInfo(absolute).absolutePath());
    if (!d->frame.save(absolute))
        return QStringLiteral("截图保存失败：%1").arg(absolute);
    d->stats = QStringLiteral("截图已保存：%1").arg(absolute);
    emit statsChanged(d->stats);
    return QString();
}

void SpiceDisplaySession::applyFrameForTest(const QImage &image, const QRect &dirty,
                                            const QSize &guestSize)
{
    d->frame = image;
    if (guestSize.isValid())
        emit frameSizeChanged(guestSize);
    emit frameUpdated(dirty.isValid() ? dirty
                                      : QRect(0, 0, image.width(), image.height()));
}

void SpiceDisplaySession::setConnectedForTest(bool connected, const QString &message)
{
    d->connected = connected;
    d->lastError = connected ? QString() : message;
    emit connectedChanged(connected, message);
}
