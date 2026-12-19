// glib 头必须最先包含，再 undef signals，最后包含 Qt 头。
#include <glib.h>

#undef signals

#include "glibeventbridge.h"

#include <QTimer>

namespace console {

struct GLibEventBridge::State {
    GMainContext *context = nullptr; // g_main_context_ref(default)
    QTimer *timer = nullptr;
};

GLibEventBridge *GLibEventBridge::instance()
{
    static GLibEventBridge *s_instance = new GLibEventBridge();
    return s_instance;
}

GLibEventBridge::GLibEventBridge(QObject *parent)
    : QObject(parent)
    , m_state(new State)
{
    const int envMs = qEnvironmentVariableIntValue("KVM_SPICE_GLIB_INTERVAL_MS");
    if (envMs > 0)
        m_intervalMs = envMs;
    m_state->context = g_main_context_ref(g_main_context_default());
    m_state->timer = new QTimer(this);
    m_state->timer->setObjectName(QStringLiteral("glibDriverTimer"));
    m_state->timer->setInterval(m_intervalMs);
    connect(m_state->timer, &QTimer::timeout, this, [] {
        iterateOnce();
    });
}

GLibEventBridge::~GLibEventBridge()
{
    stop();
    if (m_state->context)
        g_main_context_unref(m_state->context);
    delete m_state;
    m_state = nullptr;
}

bool GLibEventBridge::iterateOnce()
{
    // 阶段 1 spike 已验证：非阻塞迭代驱动 spice-glib 回调可达且稳定。
    return g_main_context_iteration(g_main_context_default(), FALSE) != FALSE;
}

QString GLibEventBridge::mode() const
{
    return QStringLiteral("nonblocking-iteration");
}

int GLibEventBridge::intervalMs() const
{
    return m_intervalMs;
}

void GLibEventBridge::start()
{
    ++m_refCount;
    if (m_refCount == 1)
        m_state->timer->start();
}

void GLibEventBridge::stop()
{
    if (m_refCount <= 0)
        return;
    --m_refCount;
    if (m_refCount == 0)
        m_state->timer->stop();
}

} // namespace console
