#include "view/systemtheme.h"

#include <DGuiApplicationHelper>
#include <DPalette>
#include <DPlatformTheme>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QFont>
#include <QFontInfo>
#include <QGuiApplication>
#include <QPalette>

DGUI_USE_NAMESPACE

namespace {

const QString kService = QStringLiteral("org.deepin.dde.Appearance1");
const QString kPath = QStringLiteral("/org/deepin/dde/Appearance1");
const QString kInterface = QStringLiteral("org.deepin.dde.Appearance1");

QVariant dbusProperty(const QString &name)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(
        kService, kPath, QStringLiteral("org.freedesktop.DBus.Properties"),
        QStringLiteral("Get"));
    msg << kInterface << name;
    const QDBusMessage reply = QDBusConnection::sessionBus().call(msg, QDBus::Block, 800);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
        return {};
    const QDBusVariant wrapped = reply.arguments().constFirst().value<QDBusVariant>();
    return wrapped.variant();
}

QString dbusActiveColors()
{
    QDBusMessage msg = QDBusMessage::createMethodCall(
        kService, kPath, kInterface, QStringLiteral("GetActiveColors"));
    const QDBusMessage reply = QDBusConnection::sessionBus().call(msg, QDBus::Block, 800);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
        return {};
    return reply.arguments().constFirst().toString();
}

QColor colorOrInvalid(const QString &text)
{
    const QColor color(text.trimmed());
    return color.isValid() ? color : QColor();
}

} // namespace

SystemTheme::SystemTheme(QObject *parent)
    : QObject(parent)
{
    // 默认值：系统外观服务不可用时保持与设计稿一致的回退色/字体。
    const QFont appFont = QGuiApplication::font();
    m_accentColor = QColor(QStringLiteral("#0081ff"));
    m_darkAccentColor = QColor(QStringLiteral("#0068d6"));
    m_fontFamily = appFont.family();
    m_fontPointSize = appFont.pointSizeF() > 0 ? appFont.pointSizeF() : 11.25;
    m_monoFontFamily = QStringLiteral("monospace");

    QDBusConnection::sessionBus().connect(
        kService, kPath, kInterface, QStringLiteral("Changed"),
        this, SLOT(onAppearanceChanged(QString, QString)));

    if (auto *helper = DGuiApplicationHelper::instance()) {
        if (auto *theme = helper->applicationTheme()) {
            connect(theme, &DPlatformTheme::activeColorChanged, this, &SystemTheme::refresh);
            connect(theme, &DPlatformTheme::darkActiveColorChanged, this, &SystemTheme::refresh);
            connect(theme, &DPlatformTheme::fontNameChanged, this, &SystemTheme::refresh);
            connect(theme, &DPlatformTheme::fontPointSizeChanged, this, &SystemTheme::refresh);
        }
    }

    refresh();
}

void SystemTheme::onAppearanceChanged(const QString &ty, const QString &value)
{
    Q_UNUSED(value)
    if (ty == QLatin1String("activecolor") || ty == QLatin1String("standardfont")
        || ty == QLatin1String("fontsize") || ty == QLatin1String("monospacefont")
        || ty == QLatin1String("globaltheme")) {
        refresh();
    }
}

void SystemTheme::refresh()
{
    bool accentChanged = false;
    bool fontChangedFlag = false;

    const QColor light = colorOrInvalid(dbusProperty(QStringLiteral("QtActiveColor")).toString());
    if (light.isValid() && light != m_accentColor) {
        m_accentColor = light;
        accentChanged = true;
    }

    const QString activeColors = dbusActiveColors();
    if (!activeColors.isEmpty()) {
        const QStringList parts = activeColors.split(QLatin1Char(','));
        const QColor dark = colorOrInvalid(parts.value(1));
        if (dark.isValid() && dark != m_darkAccentColor) {
            m_darkAccentColor = dark;
            accentChanged = true;
        }
    }

    const QString family = dbusProperty(QStringLiteral("StandardFont")).toString().trimmed();
    if (!family.isEmpty() && family != m_fontFamily) {
        m_fontFamily = family;
        fontChangedFlag = true;
    }

    const QVariant pointSizeVar = dbusProperty(QStringLiteral("FontSize"));
    if (pointSizeVar.isValid()) {
        bool ok = false;
        const qreal pointSize = pointSizeVar.toDouble(&ok);
        if (ok && pointSize > 0 && !qFuzzyCompare(pointSize, m_fontPointSize)) {
            m_fontPointSize = pointSize;
            fontChangedFlag = true;
        }
    }

    const QString mono = dbusProperty(QStringLiteral("MonospaceFont")).toString().trimmed();
    if (!mono.isEmpty() && mono != m_monoFontFamily) {
        m_monoFontFamily = mono;
        fontChangedFlag = true;
    }

    QFont probe(m_fontFamily);
    probe.setPointSizeF(m_fontPointSize);
    const int pixelSize = QFontInfo(probe).pixelSize();
    const int nextPixelSize = pixelSize > 0 ? pixelSize : qRound(m_fontPointSize * 96.0 / 72.0);
    if (nextPixelSize != m_fontPixelSize) {
        m_fontPixelSize = nextPixelSize;
        fontChangedFlag = true;
    }

    if (accentChanged || fontChangedFlag)
        applyFontAndPalette();
    if (accentChanged)
        emit accentColorChanged();
    if (fontChangedFlag)
        emit fontChanged();
}

void SystemTheme::applyFontAndPalette()
{
    QFont font(m_fontFamily);
    font.setPointSizeF(m_fontPointSize);
    QGuiApplication::setFont(font);
    // 阶段 1：不再调用 DGuiApplicationHelper::setApplicationPalette()。
    // 该调用会冻结 DTK 的应用调色板（applicationPalette() 恒返回保存值），
    // 使 setPaletteType() 对 DTK 原生标题栏/对话框标题栏/DTK 控件失效，
    // 应用内 system/light/dark 主题切换将出现「内容已切换、原生 chrome 不变」的撕裂。
    // 活动色由 Tokens（SystemTheme.accentColor）与 DTK 平台主题各自同步系统值。
}
