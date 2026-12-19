#include "uitokens_bridge.h"

#include "uitokens.h"

UITokensBridge::UITokensBridge(QObject *parent)
    : QObject(parent)
{
}

bool UITokensBridge::dark() const
{
    return m_dark;
}

void UITokensBridge::setDark(bool value)
{
    if (m_dark == value)
        return;
    m_dark = value;
    emit darkChanged();
}

static uitokens::Theme toTheme(bool dark)
{
    return dark ? uitokens::Theme::Dark : uitokens::Theme::Light;
}

QString UITokensBridge::roleColor(int roleInt) const
{
    // Role 枚举顺序与 uitokens.h 一致：0..TextPrimary/Secondary/Tertiary/Brand...
    const auto role = static_cast<uitokens::Role>(roleInt);
    return uitokens::roleColor(toTheme(m_dark), role);
}

QString UITokensBridge::textPrimary() const
{
    return uitokens::roleColor(toTheme(m_dark), uitokens::Role::TextPrimary);
}

QString UITokensBridge::brand() const
{
    return uitokens::roleColor(toTheme(m_dark), uitokens::Role::Brand);
}

QString UITokensBridge::surface() const
{
    return uitokens::roleColor(toTheme(m_dark), uitokens::Role::Surface);
}

QString UITokensBridge::danger() const
{
    return uitokens::roleColor(toTheme(m_dark), uitokens::Role::Danger);
}

double UITokensBridge::contrast() const
{
    return uitokens::contrastRatio(textPrimary(), surface());
}

double UITokensBridge::wcagContrast(const QString &fg, const QString &bg) const
{
    return uitokens::contrastRatio(fg, bg);
}
