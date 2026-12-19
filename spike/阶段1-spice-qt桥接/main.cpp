// 阶段 1 spike：验证 spice-glib 0.42 原始帧缓冲 + Qt6 自绘 + glib/Qt 事件循环桥接。
// 不接入产品主代码；仅用于技术可行性验证与帧率基线采集。
// 注意：glib/gio 的 GDBusSignalInfo::signals 与 Qt 的 signals 宏冲突，
// 必须先包含 glib/spice 头，再 undef，最后包含 Qt 头。
#include <cstring>
#include <glib.h>
#include <spice-client.h>
#include <spice-session.h>
#include <spice-channel.h>
#include <channel-display.h>
#include <channel-inputs.h>
#include <channel-cursor.h>
#undef signals

#include <QApplication>
#include <QDebug>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <cstring>

class SpiceSpikeWindow : public QWidget
{
    Q_OBJECT
public:
    explicit     SpiceSpikeWindow(const QString &host, int port, QWidget *parent = nullptr)
        : QWidget(parent), m_host(host), m_port(port)
    {
        qDebug() << "spike: ctor begin";
        setWindowTitle(QStringLiteral("SPICE/Qt 桥接 spike · %1:%2").arg(host).arg(port));
        resize(900, 620);

        m_screen = new QLabel(this);
        m_screen->setAlignment(Qt::AlignCenter);
        m_screen->setMinimumSize(640, 480);
        m_screen->setStyleSheet(QStringLiteral("background:#12181f;"));

        m_status = new QLabel(QStringLiteral("等待连接…"), this);
        m_status->setWordWrap(true);

        auto *btnClick = new QPushButton(QStringLiteral("发送鼠标点击"), this);
        auto *btnKey = new QPushButton(QStringLiteral("发送按键 A"), this);
        auto *btnCad = new QPushButton(QStringLiteral("发送 Ctrl+Alt+Del"), this);
        auto *btnQuit = new QPushButton(QStringLiteral("断开并退出"), this);
        connect(btnClick, &QPushButton::clicked, this, &SpiceSpikeWindow::sendMouseClick);
        connect(btnKey, &QPushButton::clicked, this, &SpiceSpikeWindow::sendKeyA);
        connect(btnCad, &QPushButton::clicked, this, &SpiceSpikeWindow::sendCad);
        connect(btnQuit, &QPushButton::clicked, this, &QWidget::close);

        auto *btnRow = new QHBoxLayout;
        btnRow->addWidget(btnClick);
        btnRow->addWidget(btnKey);
        btnRow->addWidget(btnCad);
        btnRow->addStretch(1);
        btnRow->addWidget(btnQuit);

        auto *root = new QVBoxLayout(this);
        root->addWidget(m_screen, 1);
        root->addLayout(btnRow);
        root->addWidget(m_status);

        // glib/Qt 桥接：用 1ms QTimer 非阻塞驱动 glib 默认主循环。
        // 生产版应改为 QSocketNotifier 监听 glib wakeup fd；spike 先验证回调可达。
        m_glibTimer = new QTimer(this);
        connect(m_glibTimer, &QTimer::timeout, this, [this]() {
            g_main_context_iteration(nullptr, FALSE);
            ++m_glibIterations;
        });
        m_glibTimer->start(1);

        m_statTimer = new QTimer(this);
        connect(m_statTimer, &QTimer::timeout, this, &SpiceSpikeWindow::refreshStatus);
        m_statTimer->start(1000);
        m_fpsClock.start();

        qDebug() << "spike: UI ready, connecting session";
        connectSession();
        QTimer::singleShot(6000, this, [this]() {
            sendMouseClick();
            sendKeyA();
            qDebug() << "spice: auto input test done";
        });
        qDebug() << "spike: ctor end";
    }

    ~SpiceSpikeWindow() override
    {
        if (m_session) {
            spice_session_disconnect(m_session);
            g_object_unref(m_session);
        }
    }

private slots:
    void sendMouseClick()
    {
        if (!m_inputs) { m_log = QStringLiteral("inputs 通道未就绪"); return; }
        spice_inputs_channel_position(SPICE_INPUTS_CHANNEL(m_inputs), 320, 240, 0, 0);
        spice_inputs_channel_button_press(SPICE_INPUTS_CHANNEL(m_inputs), SPICE_MOUSE_BUTTON_LEFT, 0);
        spice_inputs_channel_button_release(SPICE_INPUTS_CHANNEL(m_inputs), SPICE_MOUSE_BUTTON_LEFT, SPICE_MOUSE_BUTTON_MASK_LEFT);
        ++m_inputEvents;
        m_log = QStringLiteral("已发送鼠标移动 + 左键点击");
        refreshStatus();
    }

    void sendKeyA()
    {
        if (!m_inputs) { m_log = QStringLiteral("inputs 通道未就绪"); return; }
        const guint scancodeA = 0x1e; // AT 键盘扫面码：A
        spice_inputs_channel_key_press(SPICE_INPUTS_CHANNEL(m_inputs), scancodeA);
        spice_inputs_channel_key_release(SPICE_INPUTS_CHANNEL(m_inputs), scancodeA);
        ++m_inputEvents;
        m_log = QStringLiteral("已发送按键 A (scancode 0x1e)");
        refreshStatus();
    }

    void sendCad()
    {
        if (!m_inputs) { m_log = QStringLiteral("inputs 通道未就绪"); return; }
        const guint ctrl = 0x1d, alt = 0x38, del = 0x53;
        spice_inputs_channel_key_press(SPICE_INPUTS_CHANNEL(m_inputs), ctrl);
        spice_inputs_channel_key_press(SPICE_INPUTS_CHANNEL(m_inputs), alt);
        spice_inputs_channel_key_press_and_release(SPICE_INPUTS_CHANNEL(m_inputs), del);
        spice_inputs_channel_key_release(SPICE_INPUTS_CHANNEL(m_inputs), alt);
        spice_inputs_channel_key_release(SPICE_INPUTS_CHANNEL(m_inputs), ctrl);
        ++m_inputEvents;
        m_log = QStringLiteral("已发送 Ctrl+Alt+Del");
        refreshStatus();
    }

    void refreshStatus()
    {
        const qint64 now = m_fpsClock.elapsed();
        const bool secondTick = now >= 1000;
        if (secondTick) {
            m_invalidateFps = static_cast<int>(m_invalidateCount * 1000 / now);
            m_invalidateCount = 0;
            m_glibFps = static_cast<int>(m_glibIterations * 1000 / now);
            m_glibIterations = 0;
            m_fpsClock.restart();
        }
        m_status->setText(QStringLiteral(
            "会话: %1:%2 | 帧: %3x%4 stride=%5 format=%6 | primary=%7 invalidate=%8 (%9/s) | "
            "glib=%10/s | input=%11 | 光标=%12,%13 | %14")
            .arg(m_host).arg(m_port)
            .arg(m_width).arg(m_height).arg(m_stride).arg(m_format)
            .arg(m_primaryCount).arg(m_invalidateTotal).arg(m_invalidateFps)
            .arg(m_glibFps).arg(m_inputEvents)
            .arg(m_cursorX).arg(m_cursorY)
            .arg(m_log));
        if (secondTick) qDebug().noquote() << m_status->text();
    }

private:
    void connectSession()
    {
        qDebug() << "spice: session new";
        m_session = spice_session_new();
        qDebug() << "spice: g_object_set host/port" << m_host << m_port;
        // spice-session 的 host/port 属性均为 gchar*（字符串），传 int 会破坏 varargs 导致崩溃。
        const QByteArray hostBytes = m_host.toUtf8();
        const QByteArray portBytes = QByteArray::number(m_port);
        g_object_set(m_session, "host", hostBytes.constData(), "port", portBytes.constData(), nullptr);
        qDebug() << "spice: g_signal_connect";
        g_signal_connect(m_session, "channel-new", G_CALLBACK(onChannelNew), this);
        g_signal_connect(m_session, "channel-destroy", G_CALLBACK(onChannelDestroy), this);
        qDebug() << "spice: session_connect begin";
        if (!spice_session_connect(m_session)) {
            m_log = QStringLiteral("spice_session_connect 返回 FALSE");
        } else {
            m_log = QStringLiteral("已发起连接，等待 channel-new…");
        }
        qDebug() << "spice: session_connect returned";
        refreshStatus();
    }

    static void onChannelEvent(SpiceChannel *, SpiceChannelEvent event, gpointer user_data)
    {
        auto *self = static_cast<SpiceSpikeWindow *>(user_data);
        qDebug() << "spice: channel-event" << event;
        self->m_log = QStringLiteral("channel-event: %1").arg(event);
    }

    static void onChannelNew(SpiceSession *, SpiceChannel *channel, gpointer user_data)
    {
        auto *self = static_cast<SpiceSpikeWindow *>(user_data);
        gint type = SPICE_CHANNEL_NONE;
        g_object_get(channel, "channel-type", &type, nullptr);
        qDebug() << "spice: channel-new" << type << spice_channel_type_to_string(type);
        self->m_log = QStringLiteral("channel-new: type=%1 (%2)")
                          .arg(type).arg(spice_channel_type_to_string(type));
        g_signal_connect(channel, "channel-event", G_CALLBACK(onChannelEvent), self);
        const gboolean connected = spice_channel_connect(channel);
        qDebug() << "spice: spice_channel_connect returned" << connected;

        switch (type) {
        case SPICE_CHANNEL_DISPLAY:
            g_signal_connect(channel, "display-primary-create", G_CALLBACK(onPrimaryCreate), self);
            g_signal_connect(channel, "display-invalidate", G_CALLBACK(onInvalidate), self);
            g_signal_connect(channel, "display-primary-destroy", G_CALLBACK(onPrimaryDestroy), self);
            break;
        case SPICE_CHANNEL_INPUTS:
            self->m_inputs = channel;
            break;
        case SPICE_CHANNEL_CURSOR:
            g_signal_connect(channel, "cursor-set", G_CALLBACK(onCursorSet), self);
            g_signal_connect(channel, "cursor-move", G_CALLBACK(onCursorMove), self);
            g_signal_connect(channel, "cursor-hide", G_CALLBACK(onCursorHide), self);
            break;
        default:
            break;
        }
    }

    static void onChannelDestroy(SpiceSession *, SpiceChannel *channel, gpointer user_data)
    {
        auto *self = static_cast<SpiceSpikeWindow *>(user_data);
        gint type = SPICE_CHANNEL_NONE;
        g_object_get(channel, "channel-type", &type, nullptr);
        if (type == SPICE_CHANNEL_INPUTS && self->m_inputs == channel) self->m_inputs = nullptr;
        self->m_log = QStringLiteral("channel-destroy: type=%1").arg(type);
    }

    static QImage::Format qtFormat(int spiceFormat)
    {
        switch (spiceFormat) {
        case SPICE_SURFACE_FMT_32_xRGB: return QImage::Format_RGB32;
        case SPICE_SURFACE_FMT_32_ARGB: return QImage::Format_ARGB32;
        case SPICE_SURFACE_FMT_16_565:  return QImage::Format_RGB16;
        default: return QImage::Format_Invalid;
        }
    }

    static void onPrimaryCreate(SpiceChannel *, gint format, gint width, gint height,
                                gint stride, gint shmid, gpointer data, gpointer user_data)
    {
        auto *self = static_cast<SpiceSpikeWindow *>(user_data);
        self->m_format = format;
        self->m_width = width;
        self->m_height = height;
        self->m_stride = stride;
        self->m_primary = static_cast<unsigned char *>(data);
        self->m_primaryFormat = qtFormat(format);
        self->m_frame = QImage(width, height, self->m_primaryFormat);
        self->m_frame.fill(Qt::black);
        self->m_frame.save(QStringLiteral("/tmp/spice-qt-spike-frame.png"));
        ++self->m_primaryCount;
        qDebug() << "spice: primary-create" << width << height << stride << format << shmid;
        self->m_log = QStringLiteral("primary-create: %1x%2 stride=%3 fmt=%4 shmid=%5 QtFmt=%6")
                          .arg(width).arg(height).arg(stride).arg(format).arg(shmid)
                          .arg(static_cast<int>(self->m_primaryFormat));
        self->paintFrame();
    }

    static void onInvalidate(SpiceChannel *, gint x, gint y, gint w, gint h, gpointer user_data)
    {
        auto *self = static_cast<SpiceSpikeWindow *>(user_data);
        ++self->m_invalidateCount;
        ++self->m_invalidateTotal;
        if (self->m_invalidateTotal == 1) qDebug() << "spice: first invalidate" << x << y << w << h;
        if (!self->m_primary || self->m_frame.isNull()) return;
        const int bpp = self->m_frame.depth() / 8;
        x = qMax(0, x); y = qMax(0, y);
        w = qMin(w, self->m_width - x); h = qMin(h, self->m_height - y);
        for (int row = y; row < y + h; ++row) {
            std::memcpy(self->m_frame.scanLine(row) + x * bpp,
                        self->m_primary + row * self->m_stride + x * bpp,
                        static_cast<size_t>(w) * bpp);
        }
        self->paintFrame();
        // spike 证据：每次脏矩形更新后落盘当前帧，便于人工核对真实 guest 画面。
        self->m_frame.save(QStringLiteral("/tmp/spice-qt-spike-frame.png"));
    }

    static void onPrimaryDestroy(SpiceChannel *, gpointer user_data)
    {
        auto *self = static_cast<SpiceSpikeWindow *>(user_data);
        self->m_primary = nullptr;
        self->m_frame = QImage();
        self->m_log = QStringLiteral("primary-destroy");
        self->m_screen->clear();
    }

    static void onCursorSet(SpiceChannel *, gint width, gint height,
                            gint hot_x, gint hot_y, gpointer, gpointer user_data)
    {
        auto *self = static_cast<SpiceSpikeWindow *>(user_data);
        self->m_cursorVisible = true;
        self->m_cursorW = width; self->m_cursorH = height;
        self->m_cursorHotX = hot_x; self->m_cursorHotY = hot_y;
        self->paintFrame();
    }

    static void onCursorMove(SpiceChannel *, gint x, gint y, gpointer user_data)
    {
        auto *self = static_cast<SpiceSpikeWindow *>(user_data);
        self->m_cursorVisible = true;
        self->m_cursorX = x; self->m_cursorY = y;
        self->paintFrame();
    }

    static void onCursorHide(SpiceChannel *, gpointer user_data)
    {
        auto *self = static_cast<SpiceSpikeWindow *>(user_data);
        self->m_cursorVisible = false;
        self->paintFrame();
    }

    void paintFrame()
    {
        if (m_frame.isNull()) return;
        QImage out = m_frame.copy();
        if (m_cursorVisible && m_cursorW > 0 && m_cursorH > 0) {
            QPainter p(&out);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 80, 80, 180));
            p.drawRect(m_cursorX - m_cursorHotX, m_cursorY - m_cursorHotY, m_cursorW, m_cursorH);
        }
        m_screen->setPixmap(QPixmap::fromImage(out).scaled(
            m_screen->size(), Qt::KeepAspectRatio, Qt::FastTransformation));
    }

    QString m_host;
    int m_port = 5900;
    QLabel *m_screen = nullptr;
    QLabel *m_status = nullptr;
    QTimer *m_glibTimer = nullptr;
    QTimer *m_statTimer = nullptr;

    SpiceSession *m_session = nullptr;
    SpiceChannel *m_inputs = nullptr;
    unsigned char *m_primary = nullptr;
    QImage m_frame;
    QImage::Format m_primaryFormat = QImage::Format_Invalid;

    int m_format = -1, m_width = 0, m_height = 0, m_stride = 0;
    int m_primaryCount = 0, m_invalidateTotal = 0, m_invalidateCount = 0;
    int m_invalidateFps = 0, m_glibIterations = 0, m_glibFps = 0, m_inputEvents = 0;
    int m_cursorX = 0, m_cursorY = 0, m_cursorW = 0, m_cursorH = 0;
    int m_cursorHotX = 0, m_cursorHotY = 0;
    bool m_cursorVisible = false;
    QString m_log = QStringLiteral("初始化");
    QElapsedTimer m_fpsClock;
};

int main(int argc, char *argv[])
{
    qDebug() << "spike: main begin";
    QApplication app(argc, argv);
    qDebug() << "spike: QApplication ready";
    QString host = QStringLiteral("127.0.0.1");
    int port = 5900;
    if (argc > 1) host = QString::fromLocal8Bit(argv[1]);
    if (argc > 2) port = QString::fromLocal8Bit(argv[2]).toInt();
    SpiceSpikeWindow w(host, port);
    w.show();
    return app.exec();
}

#include "main.moc"
