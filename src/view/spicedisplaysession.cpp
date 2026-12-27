#ifdef KVM_HAVE_SPICE_GLIB
// glib/spice 头必须最先包含，再 undef signals，最后包含 Qt 头（否则 signals 宏冲突）。
#include <glib.h>
#include <spice-client.h>
#include <spice-session.h>
#include <spice-channel.h>
#include <channel-display.h>
#include <channel-inputs.h>
#include <channel-cursor.h>
#include <channel-main.h>
#include <spice/vd_agent.h>
#undef signals
#endif

#include "view/spicedisplaysession.h"

#include "console/glibeventbridge.h"
#include "console/spiceframe.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QRect>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVector>

#include <cerrno>
#include <cstring>
#ifdef KVM_HAVE_SPICE_GLIB
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace {

#ifdef KVM_HAVE_SPICE_GLIB
// PC AT set-1 扫描码（SPICE inputs 通道使用）。
guint letterScancode(int offset)
{
    static const guint table[26] = {
        0x1e, 0x30, 0x2e, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24,
        0x25, 0x26, 0x32, 0x31, 0x18, 0x19, 0x10, 0x13, 0x1f, 0x14,
        0x16, 0x2f, 0x11, 0x2d, 0x15, 0x2c
    };
    return (offset >= 0 && offset < 26) ? table[offset] : 0;
}

guint qtKeyToScancode(int key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        return letterScancode(key - Qt::Key_A);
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

guint keyNameToScancode(const QString &name)
{
    const QString key = name.trimmed().toLower();
    if (key.size() == 1) {
        const QChar c = key.at(0);
        if (c >= QLatin1Char('a') && c <= QLatin1Char('z'))
            return letterScancode(c.unicode() - 'a');
        if (c >= QLatin1Char('0') && c <= QLatin1Char('9'))
            return c == QLatin1Char('0') ? 0x0b : static_cast<guint>(0x02 + (c.unicode() - '1'));
    }
    if (key.startsWith(QLatin1Char('f'))) {
        bool ok = false;
        const int n = key.mid(1).toInt(&ok);
        if (ok && n >= 1 && n <= 12)
            return n <= 10 ? static_cast<guint>(0x3b + (n - 1)) : (n == 11 ? 0x57u : 0x58u);
    }
    if (key == QLatin1String("ctrl") || key == QLatin1String("control")) return 0x1d;
    if (key == QLatin1String("alt")) return 0x38;
    if (key == QLatin1String("shift")) return 0x2a;
    if (key == QLatin1String("meta") || key == QLatin1String("super") || key == QLatin1String("win"))
        return 0x5b;
    if (key == QLatin1String("delete") || key == QLatin1String("del")) return 0x53;
    if (key == QLatin1String("backspace") || key == QLatin1String("bksp")) return 0x0e;
    if (key == QLatin1String("print") || key == QLatin1String("prtsc")
        || key == QLatin1String("printscreen") || key == QLatin1String("sysrq"))
        return 0x37;
    if (key == QLatin1String("esc") || key == QLatin1String("escape")) return 0x01;
    if (key == QLatin1String("tab")) return 0x0f;
    if (key == QLatin1String("enter") || key == QLatin1String("return")) return 0x1c;
    if (key == QLatin1String("space")) return 0x39;
    if (key == QLatin1String("insert") || key == QLatin1String("ins")) return 0x52;
    if (key == QLatin1String("home")) return 0x47;
    if (key == QLatin1String("end")) return 0x4f;
    if (key == QLatin1String("pageup") || key == QLatin1String("pgup")) return 0x49;
    if (key == QLatin1String("pagedown") || key == QLatin1String("pgdn")) return 0x51;
    if (key == QLatin1String("left")) return 0x4b;
    if (key == QLatin1String("right")) return 0x4d;
    if (key == QLatin1String("up")) return 0x48;
    if (key == QLatin1String("down")) return 0x50;
    return 0;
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
    SpiceChannel *mainChannel = nullptr;
    SpiceChannel *inputs = nullptr;
    SpiceChannel *cursorChannel = nullptr;
    unsigned char *primary = nullptr;   // 指向 spice 共享内存，不负责释放
    int width = 0;
    int height = 0;
    int stride = 0;
    int spiceFormat = -1;
    int preferredWidth = 0;
    int preferredHeight = 0;
    qint64 lastMonitorRequestMs = 0;
    int pendingMonitorWidth = 0;
    int pendingMonitorHeight = 0;
#endif

    QImage frame;
    QRect cursor;
    QImage cursorImage;
    QPoint cursorPos;
    QPoint cursorHot;
    bool cursorVisible = false;
    bool connected = false;
    bool agentConnected = false;
    bool active = true;
    // 断开会话/析构期间置位：GLib 回调在派发途中可能重入，任何回调看到该标志直接返回，
    // 避免访问已经置空的 channel 或正在销毁的会话对象。
    bool shuttingDown = false;
    QString peer;
    QString lastError;
    QString stats;
    int inputEvents = 0;
    int invalidateCount = 0;

#ifdef KVM_HAVE_SPICE_GLIB
    // 解绑会话与所有通道上以 Private* 作为 user_data 的 GLib 信号回调。
    // 必须同时解绑会话级信号（channel-new/channel-destroy）和逐个通道的信号：
    // spice_session_disconnect() 是异步 idle 销毁，通道与 session 的终态析构
    // 可能发生在 SpiceDisplaySession 释放之后；只要还有回调携带已释放的 Private*，
    // GLib 主循环下一次派发就会触发 SIGSEGV。
    static void detachSessionHandlers(SpiceSession *session, Private *p)
    {
        if (!session)
            return;
        g_signal_handlers_disconnect_by_data(session, p);
        GList *channels = spice_session_get_channels(session);
        for (GList *l = channels; l != nullptr; l = l->next) {
            if (l->data)
                g_signal_handlers_disconnect_by_data(l->data, p);
        }
        g_list_free(channels);
    }

    static bool mainAgentConnected(SpiceMainChannel *main)
    {
        if (!main)
            return false;
        gboolean connected = FALSE;
        g_object_get(main, "agent-connected", &connected, nullptr);
        return connected == TRUE;
    }

    static void updateAgentState(Private *p)
    {
        if (!p || p->shuttingDown)
            return;
        const bool now = p->mainChannel
                       && mainAgentConnected(SPICE_MAIN_CHANNEL(p->mainChannel));
        if (p->agentConnected == now)
            return;
        p->agentConnected = now;
        emit p->self->agentConnectedChanged(now);
    }

    // 把旧格式显示器配置帧直接写到主通道底层 socket。
    // spice-gtk 0.42 的 spice_main_channel_send_monitor_config() 会无条件附带
    // VD_AGENT_CONFIG_MONITORS_FLAG_PHYSICAL_SIZE 与 VDAgentMonitorMM 数组，
    // 而 deepin 25/27 自带的 spice-vdagent 0.22.1 按旧长度
    // （sizeof(VDAgentMonitorsConfig) + n*sizeof(VDAgentMonConfig)）精确校验，
    // 长度不符会报 "invalid message size for VDAgentMonitorsConfig" 并丢弃消息，
    // 导致分辨率请求永远不生效。这里自己构造不带物理尺寸数组的消息发送。
    static bool sendLegacyMonitorConfigFrame(Private *p, int width, int height)
    {
        if (!p || p->shuttingDown || !p->mainChannel)
            return false;
        SpiceChannel *channel = p->mainChannel;
        // TLS 会话下不能绕过 spice-glib 加密层直接写明文，退回库默认发送。
        if (p->session) {
            gchar *tlsPort = nullptr;
            g_object_get(p->session, "tls-port", &tlsPort, nullptr);
            const bool hasTls = tlsPort && tlsPort[0] != '\0';
            g_free(tlsPort);
            if (hasTls)
                return false;
        }
        // 只支持 mini header（现代 spice-server 默认协商）；否则退回库默认发送。
        if (!spice_channel_test_common_capability(channel, SPICE_COMMON_CAP_MINI_HEADER))
            return false;
        GSocket *sock = nullptr;
        g_object_get(channel, "socket", &sock, nullptr);
        if (!sock)
            return false;
        const QByteArray frame = console::spiceframe::legacyMonitorConfigFrame(width, height);
        if (frame.isEmpty()) {
            g_object_unref(sock);
            return false;
        }
        const int fd = g_socket_get_fd(sock);
        if (fd < 0) {
            g_object_unref(sock);
            return false;
        }
        bool ok = true;
        int offset = 0;
        const int total = frame.size();
        while (offset < total) {
            const ssize_t n = ::send(fd, frame.constData() + offset,
                                     static_cast<size_t>(total - offset), MSG_NOSIGNAL);
            if (n > 0) {
                offset += static_cast<int>(n);
                continue;
            }
            if (n < 0 && errno == EINTR)
                continue;
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                // 本地 socket 短暂写满：等可写后再发，避免半帧。
                g_usleep(2000);
                continue;
            }
            ok = false;
            break;
        }
        g_object_unref(sock);
        return ok;
    }

    static bool sendMonitorConfigNow(Private *p, int width, int height)
    {
        if (!p || p->shuttingDown || !p->mainChannel || width <= 0 || height <= 0)
            return false;
        auto *main = SPICE_MAIN_CHANNEL(p->mainChannel);
        // spice-glib 的 display 默认是 DISPLAY_UNDEFINED；只设宽高不会生成有效
        // 监视器配置，必须显式启用 0 号显示器，否则客户机收到空配置而不改分辨率。
        spice_main_channel_update_display_enabled(main, 0, TRUE, FALSE);
        spice_main_channel_update_display(main, 0, 0, 0, width, height, FALSE);
        // spice-gtk 要求客户机代理已连接才允许发送显示器配置；
        // 代理上线后由 main-agent-update 回调再次触发补发。
        if (!mainAgentConnected(main))
            return false;
        // 优先发旧格式（兼容 spice-vdagent 0.22.1）；失败再退回库默认实现。
        if (sendLegacyMonitorConfigFrame(p, width, height))
            return true;
        return spice_main_channel_send_monitor_config(main) == TRUE;
    }

    static void sendMonitorConfig(Private *p)
    {
        if (!p || p->shuttingDown || !p->mainChannel
            || p->preferredWidth <= 0 || p->preferredHeight <= 0)
            return;
        sendMonitorConfigNow(p, p->preferredWidth, p->preferredHeight);
    }

    static void onMainAgentUpdate(SpiceChannel *, gpointer data)
    {
        auto *p = static_cast<Private *>(data);
        // 关机/断开时 spice-gtk 会在通道销毁途中发射 main-agent-update；
        // 此时 mainChannel 可能已经释放，必须先检查关闭标志再访问。
        if (!p || p->shuttingDown)
            return;
        updateAgentState(p);
        sendMonitorConfig(p);
    }

    static void onChannelEvent(SpiceChannel *, SpiceChannelEvent event, gpointer data)
    {
        auto *p = static_cast<Private *>(data);
        if (!p || p->shuttingDown)
            return;
        if (event == SPICE_CHANNEL_OPENED) {
            updateAgentState(p);
            if (p->mainChannel)
                sendMonitorConfig(p);
            return;
        }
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
        if (!p || p->shuttingDown || !channel)
            return;
        gint type = SPICE_CHANNEL_NONE;
        g_object_get(channel, "channel-type", &type, nullptr);
        // 先挂信号再 connect：虚拟机关机时 channel 可能在 connect 过程中同步失败/销毁，
        // 若先 connect 再挂信号会对已释放的 channel 调用 g_signal_connect。
        g_signal_connect(channel, "channel-event", G_CALLBACK(onChannelEvent), p);
        switch (type) {
        case SPICE_CHANNEL_MAIN:
            p->mainChannel = channel;
            g_signal_connect(channel, "main-agent-update", G_CALLBACK(onMainAgentUpdate), p);
            updateAgentState(p);
            sendMonitorConfig(p);
            break;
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
        // 阶段 1 实证：channel-new 后必须显式 connect，否则 display/inputs 信号不触发。
        spice_channel_connect(channel);
    }

    static void onChannelDestroy(SpiceSession *, SpiceChannel *channel, gpointer data)
    {
        auto *p = static_cast<Private *>(data);
        if (!p || p->shuttingDown || !channel)
            return;
        gint type = SPICE_CHANNEL_NONE;
        g_object_get(channel, "channel-type", &type, nullptr);
        if (type == SPICE_CHANNEL_MAIN && p->mainChannel == channel) {
            p->mainChannel = nullptr;
            updateAgentState(p);
        }
        if (type == SPICE_CHANNEL_INPUTS && p->inputs == channel)
            p->inputs = nullptr;
        if (type == SPICE_CHANNEL_CURSOR && p->cursorChannel == channel)
            p->cursorChannel = nullptr;
    }

    static void onPrimaryCreate(SpiceChannel *, gint format, gint width, gint height,
                                gint stride, gint, gpointer data, gpointer userData)
    {
        auto *p = static_cast<Private *>(userData);
        if (!p || p->shuttingDown)
            return;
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
        if (p->pendingMonitorWidth > 0 && p->pendingMonitorHeight > 0
            && width == p->pendingMonitorWidth && height == p->pendingMonitorHeight) {
            p->stats = QStringLiteral("客户机已应用分辨率 %1×%2").arg(width).arg(height);
            p->pendingMonitorWidth = 0;
            p->pendingMonitorHeight = 0;
        }
        emit p->self->connectedChanged(true, QStringLiteral("已连接"));
        emit p->self->frameSizeChanged(QSize(width, height));
        emit p->self->statsChanged(p->stats);
        emit p->self->frameUpdated(QRect(0, 0, width, height));
    }

    static void onInvalidate(SpiceChannel *, gint x, gint y, gint w, gint h, gpointer userData)
    {
        auto *p = static_cast<Private *>(userData);
        if (!p || p->shuttingDown)
            return;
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
            unsigned char *dst = p->frame.scanLine(row) + dirty.left() * bpp;
            std::memcpy(dst,
                        p->primary + row * p->stride + dirty.left() * bpp,
                        static_cast<size_t>(count));
            if (bpp == 4) {
                // xRGB 客户机帧的保留字节常为 0；强制不透明，避免被绘制成透明穿透到桌面壁纸。
                for (int i = 0; i < count; i += 4)
                    dst[i + 3] = 0xFF;
            }
        }
        ++p->invalidateCount;
        emit p->self->frameUpdated(dirty);
    }

    static void onPrimaryDestroy(SpiceChannel *, gpointer userData)
    {
        auto *p = static_cast<Private *>(userData);
        if (!p || p->shuttingDown)
            return;
        p->primary = nullptr;
        // 保留最后一帧：系统升级时客户机图形服务会短暂停止，SPICE primary 被销毁，
        // 但画面本身并未“断线”。清掉 frame 会让 UI 只剩黑屏，用户无法判断状态。
        p->connected = false;
        p->lastError = QStringLiteral("客户机显示服务已停止（可能正在升级/重启图形服务），画面暂不可用");
        emit p->self->connectedChanged(false, p->lastError);
    }

    static void onCursorSet(SpiceChannel *, gint width, gint height,
                            gint hotX, gint hotY, gpointer rgba, gpointer userData)
    {
        auto *p = static_cast<Private *>(userData);
        if (!p || p->shuttingDown)
            return;
        if (width <= 0 || height <= 0 || !rgba) {
            p->cursorImage = QImage();
            p->cursorVisible = false;
            p->cursor = QRect();
            emit p->self->cursorChanged(QRect());
            return;
        }
        const QImage wrapped(static_cast<const uchar *>(rgba), width, height, width * 4,
                             QImage::Format_ARGB32);
        p->cursorImage = wrapped.copy();
        p->cursorHot = QPoint(hotX, hotY);
        p->cursorVisible = true;
        p->cursor = QRect(p->cursorPos.x() - hotX, p->cursorPos.y() - hotY, width, height);
        emit p->self->cursorChanged(p->cursor);
    }

    static void onCursorMove(SpiceChannel *, gint x, gint y, gpointer userData)
    {
        auto *p = static_cast<Private *>(userData);
        if (!p || p->shuttingDown)
            return;
        p->cursorPos = QPoint(x, y);
        if (p->cursorVisible && !p->cursorImage.isNull()) {
            p->cursor = QRect(x - p->cursorHot.x(), y - p->cursorHot.y(),
                              p->cursorImage.width(), p->cursorImage.height());
            emit p->self->cursorChanged(p->cursor);
        }
    }

    static void onCursorHide(SpiceChannel *, gpointer userData)
    {
        auto *p = static_cast<Private *>(userData);
        if (!p || p->shuttingDown)
            return;
        p->cursorVisible = false;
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
    // 析构期间的断开不能向外发信号：父控制器（如 ConsoleController）的成员可能已先于
    // QObject 子对象析构，或 QML 正在销毁页面，此时回调到半销毁对象会二次崩溃。
    blockSignals(true);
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
bool SpiceDisplaySession::isAgentConnected() const { return d->agentConnected; }
QString SpiceDisplaySession::peer() const { return d->peer; }
QSize SpiceDisplaySession::frameSize() const { return d->frame.size(); }
QString SpiceDisplaySession::stats() const { return d->stats; }
QString SpiceDisplaySession::lastError() const { return d->lastError; }
bool SpiceDisplaySession::isActive() const { return d->active; }
QImage SpiceDisplaySession::frame() const { return d->frame; }
QRect SpiceDisplaySession::cursorRect() const { return d->cursor; }
QImage SpiceDisplaySession::cursorImage() const { return d->cursorImage; }
QPoint SpiceDisplaySession::cursorPosition() const { return d->cursorPos; }
QPoint SpiceDisplaySession::cursorHotSpot() const { return d->cursorHot; }
bool SpiceDisplaySession::cursorVisible() const { return d->cursorVisible; }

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
    // 新会话开始前解除完整关闭态守卫；disconnect() 之后若一直未重连则保持守卫，
    // 即使有在途回调在断开返回后继续执行也会立即退出。
    d->shuttingDown = false;
    const QString trimmedHost = host.trimmed();
    const QString trimmedPort = port.trimmed();
    if (trimmedHost.isEmpty() || trimmedPort.isEmpty()) {
        d->shuttingDown = true;
        return QStringLiteral("SPICE 端点为空");
    }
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
    d->shuttingDown = true;
    if (d->session) {
        // 先置关闭标志并解绑会话/通道信号：spice_session_disconnect() 只是把通道销毁
        // 排进 GLib idle 回调（session_disconnect_idle），真正析构可能晚于本函数，
        // 甚至晚于 SpiceDisplaySession 被 deleteLater() 释放。期间 GLib 仍会向旧通道
        // 派发 channel-destroy / main-agent-update，若回调仍携带 Private* 就会访问
        // 已释放内存（2.0.8 打开 VM 后切主页/关机/双击 VM 闪退根因）。
        SpiceSession *session = d->session;
        d->session = nullptr;
        Private::detachSessionHandlers(session, d);
        d->mainChannel = nullptr;
        d->inputs = nullptr;
        d->cursorChannel = nullptr;
        d->primary = nullptr;
        d->width = 0;
        d->height = 0;
        d->stride = 0;
        d->spiceFormat = -1;
        // 期望尺寸属于当前会话；切换到另一台 VM 时不能把旧窗口尺寸带到新会话。
        d->preferredWidth = 0;
        d->preferredHeight = 0;
        spice_session_disconnect(session);
        g_object_unref(session);
    }
#endif
    d->frame = QImage();
    d->cursor = QRect();
    d->cursorImage = QImage();
    d->cursorVisible = false;
    d->connected = false;
    if (d->agentConnected) {
        d->agentConnected = false;
        emit agentConnectedChanged(false);
    }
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
    // 客户机使用 USB tablet（绝对坐标）：先同步位置，再按/放按钮。
    spice_inputs_channel_position(inputs, x, y, 0, mask);
    if (action == 0) {
        ++d->inputEvents;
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

void SpiceDisplaySession::sendMouseWheel(int x, int y, int delta)
{
#ifdef KVM_HAVE_SPICE_GLIB
    if (!d->inputs || delta == 0)
        return;
    auto *inputs = SPICE_INPUTS_CHANNEL(d->inputs);
    const int steps = qBound(-10, delta / 120, 10);
    const int count = steps == 0 ? (delta > 0 ? 1 : -1) : steps;
    const int button = count > 0 ? SPICE_MOUSE_BUTTON_UP : SPICE_MOUSE_BUTTON_DOWN;
    const int buttonMask = count > 0 ? SPICE_MOUSE_BUTTON_MASK_UP : SPICE_MOUSE_BUTTON_MASK_DOWN;
    spice_inputs_channel_position(inputs, x, y, 0, 0);
    for (int i = 0; i < qAbs(count); ++i) {
        spice_inputs_channel_button_press(inputs, button, buttonMask);
        spice_inputs_channel_button_release(inputs, button, 0);
    }
    ++d->inputEvents;
#else
    Q_UNUSED(x); Q_UNUSED(y); Q_UNUSED(delta);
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

void SpiceDisplaySession::sendKeyCombo(const QString &combo)
{
    const QString trimmed = combo.trimmed();
#ifdef KVM_HAVE_SPICE_GLIB
    if (d->inputs && !trimmed.isEmpty()) {
        const QStringList parts = trimmed.split(QLatin1Char('+'), Qt::SkipEmptyParts);
        QVector<guint> codes;
        bool valid = !parts.isEmpty();
        for (const QString &part : parts) {
            const guint code = keyNameToScancode(part);
            if (!code) {
                valid = false;
                break;
            }
            codes.append(code);
        }
        if (valid) {
            auto *inputs = SPICE_INPUTS_CHANNEL(d->inputs);
            for (int i = 0; i + 1 < codes.size(); ++i)
                spice_inputs_channel_key_press(inputs, codes.at(i));
            spice_inputs_channel_key_press_and_release(inputs, codes.last());
            for (int i = codes.size() - 2; i >= 0; --i)
                spice_inputs_channel_key_release(inputs, codes.at(i));
            ++d->inputEvents;
        }
    }
#endif
    d->stats = QStringLiteral("%1 已发送 · 输入事件 %2").arg(trimmed).arg(d->inputEvents);
    emit statsChanged(d->stats);
}

void SpiceDisplaySession::setPreferredDisplaySize(int width, int height)
{
    if (width <= 0 || height <= 0)
        return;
#ifdef KVM_HAVE_SPICE_GLIB
    // 更新期望尺寸并立即尝试下发：主通道未就绪/agent 未上线时只记录，
    // 由 SPICE_CHANNEL_OPENED / main-agent-update 回调补发；已连接时窗口缩放
    // 必须重新发送，否则客户机分辨率会一直停留在首次连接时的尺寸。
    d->preferredWidth = width;
    d->preferredHeight = height;
    Private::sendMonitorConfig(d);
#else
    Q_UNUSED(width); Q_UNUSED(height);
#endif
}

bool SpiceDisplaySession::applyMonitorConfig(int width, int height)
{
#ifdef KVM_HAVE_SPICE_GLIB
    if (width <= 0 || height <= 0 || !d->mainChannel)
        return false;
    d->preferredWidth = width;
    d->preferredHeight = height;
    Private::updateAgentState(d);
    if (!d->agentConnected) {
        d->stats = QStringLiteral("请求客户机分辨率 %1×%2（等待客户机代理）")
                       .arg(width).arg(height);
        emit statsChanged(d->stats);
        return false;
    }
    if (!Private::sendMonitorConfigNow(d, width, height)) {
        d->stats = QStringLiteral("请求客户机分辨率 %1×%2（发送失败）").arg(width).arg(height);
        emit statsChanged(d->stats);
        return false;
    }
    // spice-glib 的 send_monitor_config 只返回“已排队”；真正的生效信号是
    // SpiceDisplayChannel 的 monitor-config 信号（客户机回送新尺寸）。
    // 记录发送时间，供超时后区分“客户机拒绝/未运行用户代理”与“已应用”。
    d->lastMonitorRequestMs = QDateTime::currentMSecsSinceEpoch();
    d->pendingMonitorWidth = width;
    d->pendingMonitorHeight = height;
    d->stats = QStringLiteral("请求客户机分辨率 %1×%2（等待客户机确认）")
                   .arg(width).arg(height);
    emit statsChanged(d->stats);
    return true;
#else
    Q_UNUSED(width); Q_UNUSED(height);
    return false;
#endif
}

void SpiceDisplaySession::requestFullRepaint()
{
    if (!d->connected || d->frame.isNull())
        return;
#ifdef KVM_HAVE_SPICE_GLIB
    // 请求发出后若 5 秒仍未见客户机回送新尺寸，明确告知“已发送但客户机未应用”，
    // 避免界面一直停留在“等待客户机确认”，让用户误以为已生效。
    if (d->pendingMonitorWidth > 0 && d->lastMonitorRequestMs > 0
        && QDateTime::currentMSecsSinceEpoch() - d->lastMonitorRequestMs > 5000) {
        d->stats = QStringLiteral("已发送分辨率 %1×%2，但客户机未应用（请确认客户机桌面会话中 spice-vdagent 用户进程正在运行，且显卡为 qxl/virtio 并已安装对应驱动；vmvga 下仅支持放大分辨率）")
                       .arg(d->pendingMonitorWidth).arg(d->pendingMonitorHeight);
        d->pendingMonitorWidth = 0;
        d->pendingMonitorHeight = 0;
        emit statsChanged(d->stats);
    }
#endif
    emit frameUpdated(QRect(0, 0, d->frame.width(), d->frame.height()));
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
