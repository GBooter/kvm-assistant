// P0-S1 性能探针（CPU-only 降级版，定 Q4 参考下界）：
// 环境无 QtQuick 开发头时，直接测 QQuickPaintedItem::paint 的核心成本——
// 1080p 静态帧的 QImage blit 吞吐（drawImage 等价路径）。
// 真实 QQuickPaintedItem 帧率需 dev 包安装后跑 spice_probe.cpp（见 README）。
// 编译：g++ -O2 -fPIC spice_cpu_probe.cpp -o spice_cpu_probe \
//          -I/usr/include/x86_64-linux-gnu/qt6 -I/usr/include/x86_64-linux-gnu/qt6/QtCore \
//          -I/usr/include/x86_64-linux-gnu/qt6/QtGui \
//          -lQt6Core -lQt6Gui
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDebug>
#include <QElapsedTimer>
#include <QImage>
#include <QPainter>

#include <cstdio>
#include <cstring>
#include <sys/resource.h>
#include <unistd.h>

static QImage makeFrame(const QSize &size)
{
    QImage frame(size, QImage::Format_RGB32);
    QPainter p(&frame);
    for (int y = 0; y < size.height(); y += 4) {
        const QColor row(static_cast<int>(40 + 200.0 * y / size.height()), 80, 160);
        p.fillRect(0, y, size.width(), 4, row);
    }
    p.setPen(QColor(200, 200, 200));
    for (int x = 0; x < size.width(); x += 80)
        p.drawLine(x, 0, x, size.height());
    p.end();
    return frame;
}

static double cpuSeconds()
{
    struct rusage usage;
    if (getrusage(RUSAGE_SELF, &usage) != 0)
        return -1.0;
    return usage.ru_utime.tv_sec + usage.ru_utime.tv_usec / 1e6
         + usage.ru_stime.tv_sec + usage.ru_stime.tv_usec / 1e6;
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addOption({{"f", "frames"}, QStringLiteral("帧数（默认 300）"), QStringLiteral("300")});
    parser.addOption({QStringLiteral("size"), QStringLiteral("WxH（默认 1920x1080）"),
                      QStringLiteral("1920x1080")});
    parser.process(app);

    const int frames = parser.value(QStringLiteral("frames")).toInt();
    const QString s = parser.value(QStringLiteral("size"));
    const int xi = s.indexOf('x');
    const QSize size(xi > 0 ? s.left(xi).toInt() : 1920,
                     xi > 0 ? s.mid(xi + 1).toInt() : 1080);

    const QImage frame = makeFrame(size);          // 模拟 SPICE primary 帧缓冲（一次性）
    QImage target(size, QImage::Format_RGB32);     // 模拟 paint device

    const double cpuBefore = cpuSeconds();
    QElapsedTimer timer;
    timer.start();
    for (int i = 0; i < frames; ++i) {
        QPainter p(&target);
        p.drawImage(QRect(QPoint(0, 0), size), frame);  // 等价 QQuickPaintedItem::paint
        p.end();
    }
    const qint64 ms = timer.elapsed();
    const double cpuDelta = cpuSeconds() - cpuBefore;
    const double fps = ms > 0 ? frames * 1000.0 / ms : 0.0;
    const double cpuPct = (cpuDelta >= 0 && ms > 0) ? (cpuDelta / (ms / 1000.0) * 100.0) : -1.0;

    qInfo().noquote() << QStringLiteral(
        "[P0-SPICE-CPU] %1x%2 frames=%3 elapsed=%4ms blitFps=%5 cpu≈%6% "
        "(QQuickPaintedItem::paint 下界参考)")
                             .arg(size.width()).arg(size.height()).arg(frames).arg(ms)
                             .arg(QString::number(fps, 'f', 1))
                             .arg(QString::number(cpuPct, 'f', 1));
    return 0;
}
