#ifndef KVM_CONSOLE_SPICEGRAPHICS_H
#define KVM_CONSOLE_SPICEGRAPHICS_H

// 运行态 SPICE 图形配置的纯数据模型与解析（阶段 2）。
// 不依赖 spice-glib / libvirt：只吃一段 domain XML 字符串，输出连接端点。
// libvirt 9.10 无 virDomainGetGraphicsURI()，必须由调用方先用
// virDomainGetXMLDesc(VIR_DOMAIN_XML_SECURE) 取运行态 XML 再喂进来。
// 解析逻辑为纯函数，单测不需要真实虚拟机或图形会话。

#include <QString>

namespace console {

struct SpiceGraphics {
    QString host;      // listen 地址；空时调用方应填 127.0.0.1
    int port = 0;      // 明文端口（autoport 分配）
    QString tlsPort;   // TLS 端口，可能为空
    QString password;  // <graphics passwd='...'>，来自 SECURE XML；日志禁止打印
    bool valid() const { return port > 0 && port <= 65535; }
};

namespace spicegraphics {

// 从 <graphics type='spice' .../> 解析端点。取第一个 spice graphics 元素；
// 找不到或端口非法时返回 valid()==false 的默认值。
// 注意：XML 可能同时含 VNC graphics，必须按 type 过滤。
SpiceGraphics parse(const QString &xml);

// 把 listen 属性归一为可连接的主机：'' / '0.0.0.0' / '::' → 回环地址。
// 其余原样返回（IPv6 字面量调用方自行加方括号）。
QString normalizeHost(const QString &listen);

// 校验端口字符串（供解析与单测复用）：纯十进制、1..65535。
bool parsePort(const QString &text, int *out);

} // namespace spicegraphics
} // namespace console

#endif // KVM_CONSOLE_SPICEGRAPHICS_H
