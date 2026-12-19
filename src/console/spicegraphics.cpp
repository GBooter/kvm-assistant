#include "spicegraphics.h"

#include <QXmlStreamReader>

namespace console {
namespace spicegraphics {

namespace {

constexpr int kLoopbackHost = 0; // 仅占位，避免魔法数字散落；真正回环用字符串。

} // namespace

QString normalizeHost(const QString &listen)
{
    const QString value = listen.trimmed();
    if (value.isEmpty() || value == QLatin1String("0.0.0.0") ||
        value == QLatin1String("::") || value == QLatin1String("*"))
        return QStringLiteral("127.0.0.1");
    return value;
}

bool parsePort(const QString &text, int *out)
{
    if (text.isEmpty())
        return false;
    bool ok = false;
    const int port = text.toInt(&ok, 10);
    if (!ok || port < 1 || port > 65535)
        return false;
    if (out)
        *out = port;
    return true;
}

SpiceGraphics parse(const QString &xml)
{
    SpiceGraphics result;
    if (xml.trimmed().isEmpty())
        return result;

    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        if (reader.readNextStartElement() &&
            reader.name() == QLatin1String("graphics")) {
            const QXmlStreamAttributes attrs = reader.attributes();
            const QString type = attrs.value(QLatin1String("type")).toString();
            if (type == QLatin1String("spice")) {
                int port = 0;
                if (parsePort(attrs.value(QLatin1String("port")).toString(), &port)) {
                    result.port = port;
                    result.host = normalizeHost(attrs.value(QLatin1String("listen")).toString());
                    result.tlsPort = attrs.value(QLatin1String("tlsPort")).toString();
                    result.password = attrs.value(QLatin1String("passwd")).toString();
                    // 找到第一个合法 spice graphics 即返回；同一域多个 spice 图形不常见，
                    // 且多显示通道由 spice session 内部协商，端点只需一个。
                    if (result.valid())
                        break;
                }
            }
            reader.skipCurrentElement();
        }
    }
    // reader 解析出错（非法 XML）时保持默认值，不抛异常、不打印密码。
    return result;
}

} // namespace spicegraphics
} // namespace console
