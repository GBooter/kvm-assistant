#ifndef KVM_CONSOLE_GLIBEVENTBRIDGE_H
#define KVM_CONSOLE_GLIBEVENTBRIDGE_H

// glib 主循环 ↔ Qt 事件循环桥接（阶段 2 生产版，集成验证后定稿）。
//
// 驱动方式：进程共享单例，用 QTimer 周期性调用 GLib 官方非阻塞原语
//   g_main_context_iteration(default_ctx, FALSE)
// 完整完成 prepare→query→poll(0)→check→dispatch→release。所有窗口的
// SpiceDisplay 共用这一个驱动（引用计数启停），避免多实例争抢 default context。
//
// 为什么不用 QSocketNotifier（方案 §3.4 原建议，实测后放弃）：
//   spice-glib 用 GLib「默认」主循环，官方没有暴露稳定的 wakeup fd。尝试
//   g_main_context_prepare()+query() 取 fd 再用 QSocketNotifier 唤醒，会与
//   iteration 内部的 prepare/check 两次交错，破坏 pending 队列——集成验证中
//   先后触发 g_main_dispatch assertion(source==NULL) 与段错误。安全的 fd 唤醒
//   需替换 GLib 全局 poll func 或自建 GSource，侵入性大、跨桌面风险高。
//   故退回阶段 1 spike 已实证的非阻塞 iteration 路径（935 次/秒基线），
//   以可配置间隔驱动。阶段 5 若确有 CPU 占用诉求，再评估自定义 GSource。
//
// 间隔：默认 4ms（约 250 次/秒，spice 画面足够），可用环境变量
//   KVM_SPICE_GLIB_INTERVAL_MS 覆盖；设为 1 即 spike 基线。
// 全程非阻塞，绝不卡住 Qt GUI 线程。
//
// glib 类型全部隔离在 .cpp，头文件不含 glib，避免 signals 宏冲突。

#include <QObject>

namespace console {

class GLibEventBridge : public QObject
{
    Q_OBJECT

public:
    // 进程单例（懒加载，刻意不析构，避免与 Qt/GLib 静态析构顺序耦合）。
    static GLibEventBridge *instance();

    // 引用计数启停：每个 SpiceDisplay 构造 acquire、析构 release；归零才停。
    void start();
    void stop();

    // 非阻塞驱动一次迭代（公开供集成验证/诊断）。返回是否处理了事件。
    static bool iterateOnce();

    QString mode() const;
    int intervalMs() const;

private:
    explicit GLibEventBridge(QObject *parent = nullptr);
    ~GLibEventBridge() override;

    struct State;
    State *m_state = nullptr;
    int m_refCount = 0;
    // 默认 8ms：4ms 会让控制台打开期间主线程约 250Hz 唤醒；8ms 保留流畅度同时降低 CPU。
    int m_intervalMs = 8;
};

} // namespace console

#endif // KVM_CONSOLE_GLIBEVENTBRIDGE_H
