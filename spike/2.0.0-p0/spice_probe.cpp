// P0-S1 性能探针（定 Q4）：用静态/合成帧喂 QQuickPaintedItem，
// 测 1920x1080 下的 paint 帧率与 CPU，判断 QQuickPaintedItem 路线是否达标（【方案】§8.3）。
// 不引入 spice-glib 依赖：只读测 QML 渲染路径吞吐，避免 P0 依赖真机 VM 连接。
// 用法：spice_probe --frames 300 --size 1920x1080 [--backend software]
#include <QCoreApplication>
#include <QCommandLineParser>
#include <QDebug>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QQuickItem>
#include <QQuickPaintedItem>
#include <QQuickWindow>
#include <QTimer>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <unistd.h>
#include <sys/resource.h>

// 返回进程累计 CPU 秒（user+sys），用 getrusage 差值法算测量段占用率。
static double cpuSeconds()
{
    struct rusage ru;
    if (getrusage(RUSAGE_SELF, &ru) != 0)
        return -1.0;
    return ru.ru_utime.tv_sec + ru.ru_utime.tv_usec / 1e6
         + ru.ru_stime.tv_sec + ru.ru_stime.tv_usec / 1e6;
}

// 模拟 SPICE 帧源：一张预生成的 1080p QImage + 每次 update 触发脏矩形重绘。
class FakeFrameItem : public QQuickPaintedItem
{
    Q_OBJECT
public:
    FakeFrameItem()
    {
        setRenderTarget(QQuickPaintedItem::Image); // 离屏友好，等价软件后端
        setAntialiasing(false);
        setOpaquePainting(true);
    }

    void setFrameSize(const QSize &size)
    {
        m_frame = QImage(size, QImage::Format_RGB32);
        // 生成有内容的静态帧（渐变 + 网格），避免纯色被优化掉
        QPainter p(&m_frame);
        const int w = size.width(), h = size.height();
        for (int y = 0; y < h; y += 4) {
            const QColor row(static_cast<int>(40 + 200.0 * y / h), 80, 160);
            p.fillRect(0, y, w, 4, row);
        }
        p.setPen(QColor(200, 200, 200));
        for (int x = 0; x < w; x += 80)
            p.drawLine(x, 0, x, h);
        for (int y = 0; y < h; y += 80)
            p.drawLine(0, y, w, y);
        p.end();
        setSize(size);
        update();
    }

    void paint(QPainter *painter) override
    {
        if (m_frame.isNull())
            return;
        // 关键：整帧 blit，模拟 SPICE primary 帧缓冲刷新
        painter->drawImage(boundingRect(), m_frame);
        ++m_paintCalls;
    }

    int paintCalls() const { return m_paintCalls; }

private:
    QImage m_frame;
    int m_paintCalls = 0;
};

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addOption({{"f", "frames"}, QStringLiteral("渲染帧数（默认 300）"), QStringLiteral("300")});
    parser.addOption({QStringLiteral("size"), QStringLiteral("帧尺寸 WxH（默认 1920x1080）"),
                      QStringLiteral("1920x1080")});
    parser.process(app);

    const int frames = parser.value(QStringLiteral("frames")).toInt();
    const QString sizeStr = parser.value(QStringLiteral("size"));
    const int xIndex = sizeStr.indexOf('x');
    const QSize size(xIndex > 0 ? sizeStr.left(xIndex).toInt() : 1920,
                     xIndex > 0 ? sizeStr.mid(xIndex + 1).toInt() : 1080);

    QQuickWindow window;
    window.resize(size);
    window.setColor(QColor(0x12, 0x18, 0x1f));

    auto *item = new FakeFrameItem;
    item->setParentItem(window.contentItem());
    item->setFrameSize(size);

    // 离屏平台（QT_QPA_PLATFORM=offscreen）下 show() 即建立渲染表面
    window.show();
    QCoreApplication::processEvents();

    const double cpuBefore = cpuSeconds();
    QElapsedTimer timer;
    timer.start();
    for (int i = 0; i < frames; ++i) {
        item->update();
        window.grabWindow(); // 强制同步渲染一帧（软件后端出图，兼测 §2.7 grabWindow 链）
        if ((i + 1) % 50 == 0)
            QCoreApplication::processEvents();
    }
    const qint64 elapsedMs = timer.elapsed();

    const double fps = elapsedMs > 0 ? (frames * 1000.0 / elapsedMs) : 0.0;
    // CPU 占用率 = 测量段 CPU 秒 / 墙钟秒 * 100（getrusage 差值，规避 /proc 字段错位）。
    const double cpuAfter = cpuSeconds();
    double cpuPercent = -1.0;
    if (cpuBefore >= 0 && cpuAfter >= cpuBefore && elapsedMs > 0) {
        cpuPercent = (cpuAfter - cpuBefore) / (elapsedMs / 1000.0) * 100.0;
    }

    qInfo().noquote() << QStringLiteral(
        "[P0-SPICE] size=%1x%2 frames=%3 elapsed=%4ms paintCalls=%5 fps=%6 cpu≈%7%")
                             .arg(size.width()).arg(size.height())
                             .arg(frames).arg(elapsedMs).arg(item->paintCalls())
                             .arg(QString::number(fps, 'f', 1))
                             .arg(cpuPercent < 0 ? QStringLiteral("n/a")
                                                 : QString::number(cpuPercent, 'f', 1));
    return 0;
}

#include "spice_probe.moc"
