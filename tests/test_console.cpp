// 阶段 2：控制台纯逻辑单测（不依赖 spice-glib / 真实虚拟机）。
// 覆盖：运行态 XML 端点解析、帧格式/脏矩形、多标签会话管理。
#include "console/spicegraphics.h"
#include "console/spiceframe.h"
#include "console/consolesessions.h"

#include <QCoreApplication>
#include <QString>
#include <QStringList>

#include <cstdio>

namespace {

int checks = 0;
int failures = 0;

void check(bool ok, const char *what)
{
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", what);
    }
}

bool closeTo(const QString &xml)
{
    return console::spicegraphics::parse(xml).valid();
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    // ---- 端点解析 ----
    using console::spicegraphics::parse;
    using console::spicegraphics::normalizeHost;
    using console::spicegraphics::parsePort;

    int p = 0;
    check(parsePort(QStringLiteral("5900"), &p) && p == 5900, "parsePort decimal ok");
    check(!parsePort(QStringLiteral("0"), nullptr), "parsePort rejects 0");
    check(!parsePort(QStringLiteral("65536"), nullptr), "parsePort rejects 65536");
    check(!parsePort(QStringLiteral("59xx"), nullptr), "parsePort rejects non-numeric");
    check(!parsePort(QString(), nullptr), "parsePort rejects empty");

    check(normalizeHost(QString()) == QStringLiteral("127.0.0.1"), "normalizeHost empty->loopback");
    check(normalizeHost(QStringLiteral("0.0.0.0")) == QStringLiteral("127.0.0.1"), "normalizeHost wildcard->loopback");
    check(normalizeHost(QStringLiteral("192.168.1.9")) == QStringLiteral("192.168.1.9"), "normalizeHost keeps explicit");

    const QString xml = QStringLiteral(
        "<domain><devices><graphics type='spice' autoport='yes' listen='0.0.0.0' "
        "port='5912' tlsPort='5913' passwd='s3cr3t'/></devices></domain>");
    const console::SpiceGraphics g = parse(xml);
    check(g.valid(), "parse spice graphics valid");
    check(g.host == QStringLiteral("127.0.0.1"), "parse host normalized");
    check(g.port == 5912, "parse port");
    check(g.tlsPort == QStringLiteral("5913"), "parse tlsPort");
    check(g.password == QStringLiteral("s3cr3t"), "parse passwd");

    // VNC graphics 必须被忽略（type 过滤）。
    const QString vncOnly = QStringLiteral(
        "<domain><devices><graphics type='vnc' port='5901'/></devices></domain>");
    check(!parse(vncOnly).valid(), "parse ignores vnc graphics");
    // 先 vnc 后 spice：仍能取到 spice。
    const QString mixed = QStringLiteral(
        "<domain><devices>"
        "<graphics type='vnc' port='5901'/>"
        "<graphics type='spice' port='5920'/>"
        "</devices></domain>");
    check(parse(mixed).port == 5920, "parse picks spice among mixed graphics");
    // 非法 XML / 空串不崩溃。
    check(!parse(QStringLiteral("<domain><broken>")).valid(), "parse tolerates malformed xml");
    check(!parse(QString()).valid(), "parse tolerates empty xml");
    // 端口缺失（autoport 未启动域）→ 无效。
    check(!closeTo(QStringLiteral("<graphics type='spice' listen='127.0.0.1'/>")),
          "parse rejects missing port");

    // ---- 帧格式与脏矩形 ----
    using console::spiceframe::bytesPerPixel;
    using console::spiceframe::clampDirtyRect;
    using console::spiceframe::formatName;
    using console::spiceframe::rowCopyBytes;

    check(bytesPerPixel(32) == 4, "xRGB bpp=4");
    check(bytesPerPixel(96) == 4, "ARGB bpp=4");
    check(bytesPerPixel(80) == 2, "565 bpp=2");
    check(bytesPerPixel(-1) == 0, "unknown bpp=0");
    check(formatName(32) == QStringLiteral("32_xRGB"), "format name xrgb");
    check(formatName(96) == QStringLiteral("32_ARGB"), "format name argb");

    const QRect full = clampDirtyRect(0, 0, 1024, 768, 1024, 768);
    check(full == QRect(0, 0, 1024, 768), "clamp full rect");
    const QRect clipped = clampDirtyRect(1000, 700, 100, 100, 1024, 768);
    check(clipped == QRect(1000, 700, 24, 68), "clamp clips to frame edge");
    const QRect shifted = clampDirtyRect(-20, -10, 40, 30, 1024, 768);
    check(shifted == QRect(0, 0, 20, 20), "clamp shifts negative origin");
    check(clampDirtyRect(0, 0, 0, 10, 1024, 768).isEmpty(), "clamp empty width");
    check(clampDirtyRect(2000, 0, 10, 10, 1024, 768).isEmpty(), "clamp fully out of bounds");
    check(clampDirtyRect(0, 0, 10, 10, 0, 0).isEmpty(), "clamp zero frame");

    check(rowCopyBytes(100, 4) == 400, "rowCopy 100x4");
    check(rowCopyBytes(100, 2) == 200, "rowCopy 100x2");
    check(rowCopyBytes(0, 4) == 0, "rowCopy zero width");
    check(rowCopyBytes(10, 0) == 0, "rowCopy zero bpp");

    // ---- 旧格式显示器配置帧（兼容 spice-vdagent 0.22.1）----
    // spice-gtk 0.42 的 send_monitor_config 无条件附带 PHYSICAL_SIZE 数组，
    // 旧版 vdagent 按精确长度校验并丢弃；本函数构造不带该数组的旧格式消息。
    const QByteArray legacyFrame = console::spiceframe::legacyMonitorConfigFrame(1280, 720);
    check(legacyFrame.size() == 54, "legacy monitor frame size 54");
    // SpiceMiniDataHeader：type=SPICE_MSGC_MAIN_AGENT_DATA(107)，size=48
    check(static_cast<quint8>(legacyFrame.at(0)) == 107 && legacyFrame.at(1) == 0,
          "legacy frame mini-header type");
    check(static_cast<quint8>(legacyFrame.at(2)) == 48 && legacyFrame.at(3) == 0
              && legacyFrame.at(4) == 0 && legacyFrame.at(5) == 0,
          "legacy frame mini-header size");
    // VDAgentMessage：protocol=1, type=2(MONITORS_CONFIG), size=28
    check(static_cast<quint8>(legacyFrame.at(6)) == 1, "legacy frame agent protocol");
    check(static_cast<quint8>(legacyFrame.at(10)) == 2, "legacy frame agent msg type");
    check(static_cast<quint8>(legacyFrame.at(22)) == 28, "legacy frame agent msg size");
    // VDAgentMonitorsConfig：num=1, flags=USE_POS(1)，不含 PHYSICAL_SIZE(2)
    check(static_cast<quint8>(legacyFrame.at(26)) == 1, "legacy frame monitor count");
    check(static_cast<quint8>(legacyFrame.at(30)) == 1, "legacy frame flags only USE_POS");
    // VDAgentMonConfig：height=720, width=1280, depth=32
    check(static_cast<quint8>(legacyFrame.at(34)) == 0xD0
              && static_cast<quint8>(legacyFrame.at(35)) == 0x02,
          "legacy frame height 720");
    check(static_cast<quint8>(legacyFrame.at(38)) == 0x00
              && static_cast<quint8>(legacyFrame.at(39)) == 0x05,
          "legacy frame width 1280");
    check(static_cast<quint8>(legacyFrame.at(42)) == 32, "legacy frame depth 32");
    check(console::spiceframe::legacyMonitorConfigFrame(0, 720).isEmpty(),
          "legacy frame rejects zero width");
    check(console::spiceframe::legacyMonitorConfigFrame(1280, -1).isEmpty(),
          "legacy frame rejects negative height");

    // ---- 控制台缩放采样策略：放大用最近邻保持文字锐利，缩小平滑 ----
    // 客户机 BIOS/GRUB/启动画面分辨率低（640×480、1024×768），窗口放大后必须
    // 用最近邻，否则平滑插值会把小字笔画抹糊导致 GRUB 中文菜单无法辨认。
    check(console::spiceframe::useNearestFilter(1024, 768, 1920, 1440),
          "enlarged frame uses nearest filter");
    check(console::spiceframe::useNearestFilter(640, 480, 1920, 1080),
          "low-res boot frame enlarged uses nearest filter");
    check(!console::spiceframe::useNearestFilter(1920, 1080, 1280, 720),
          "shrunk frame keeps smooth filter");
    check(!console::spiceframe::useNearestFilter(1920, 1200, 1920, 1200),
          "1:1 frame does not need nearest filter");
    check(!console::spiceframe::useNearestFilter(0, 768, 1920, 1440),
          "zero source rejects nearest filter");
    check(!console::spiceframe::useNearestFilter(1024, 768, 0, 0),
          "zero target rejects nearest filter");
    check(console::spiceframe::useNearestFilter(1024, 768, 1280, 960),
          "enlarged in one dimension uses nearest filter");

    // ---- 多标签会话管理 ----
    console::ConsoleSessionManager mgr;
    int sessionChanges = 0;
    int currentChanges = 0;
    QObject::connect(&mgr, &console::ConsoleSessionManager::sessionsChanged,
                     &app, [&sessionChanges] { ++sessionChanges; });
    QObject::connect(&mgr, &console::ConsoleSessionManager::currentChanged,
                     &app, [&currentChanges] { ++currentChanges; });

    check(mgr.count() == 0, "manager starts empty");
    check(!mgr.close(QStringLiteral("vm1")), "close unknown fails");
    check(!mgr.setConnected(QStringLiteral("vm1"), true), "setConnected unknown fails");
    check(!mgr.open(QStringLiteral("  "), QStringLiteral("h"), 5900), "open blank name rejected");

    check(mgr.open(QStringLiteral("vm1"), QStringLiteral("127.0.0.1"), 5900), "open vm1");
    check(mgr.count() == 1 && mgr.contains(QStringLiteral("vm1")), "vm1 present");
    check(mgr.current() == QStringLiteral("vm1"), "first session becomes current");
    check(sessionChanges == 1, "open emits sessionsChanged once");
    check(mgr.open(QStringLiteral("vm1"), QStringLiteral("127.0.0.1"), 5999) == false,
          "re-open same domain is idempotent (no new session)");
    check(mgr.count() == 1, "idempotent open keeps count");
    check(mgr.sessions().at(0).port == 5999, "idempotent open refreshes endpoint");

    check(mgr.open(QStringLiteral("vm2"), QStringLiteral("127.0.0.1"), 5901), "open vm2");
    check(mgr.count() == 2, "two sessions");
    check(mgr.sessionNames() == QStringList{QStringLiteral("vm1"), QStringLiteral("vm2")},
          "sessionNames ordered");
    check(mgr.current() == QStringLiteral("vm1"), "opening vm2 keeps current vm1");

    mgr.setCurrent(QStringLiteral("vm2"));
    check(mgr.current() == QStringLiteral("vm2"), "setCurrent switches");
    mgr.setCurrent(QStringLiteral("ghost"));
    check(mgr.current() == QStringLiteral("vm2"), "setCurrent rejects unknown domain");

    check(mgr.setConnected(QStringLiteral("vm1"), true), "setConnected known ok");
    check(mgr.sessions().at(0).connected, "connected flag readable");

    // 关闭一个会话不得影响另一个（核心验收语义）。
    check(mgr.close(QStringLiteral("vm1")), "close vm1");
    check(mgr.count() == 1 && !mgr.contains(QStringLiteral("vm1")), "vm1 removed");
    check(mgr.contains(QStringLiteral("vm2")), "vm2 unaffected after closing vm1");
    check(mgr.current() == QStringLiteral("vm2"), "current stays on surviving vm2");

    // 关闭当前会话时自动落到相邻标签。
    check(mgr.close(QStringLiteral("vm2")), "close vm2 (current)");
    check(mgr.count() == 0, "all sessions closed");
    check(mgr.current().isEmpty(), "current cleared when empty");

    mgr.open(QStringLiteral("a"), QStringLiteral("h"), 1);
    mgr.open(QStringLiteral("b"), QStringLiteral("h"), 2);
    mgr.setCurrent(QStringLiteral("b"));
    check(mgr.close(QStringLiteral("b")), "close current b");
    check(mgr.current() == QStringLiteral("a"), "close current falls back to neighbor a");
    mgr.closeAll();
    check(mgr.count() == 0, "closeAll clears everything");

    std::printf("console pure-logic: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
