#include "uitokens.h"

namespace uitokens {

QString errorColor()
{
    return QStringLiteral("#c62828");
}

QString successColor()
{
    return QStringLiteral("#2e7d32");
}

QString errorTextStyle()
{
    return QStringLiteral("color: %1;").arg(errorColor());
}

QString successTextStyle()
{
    return QStringLiteral("color: %1;").arg(successColor());
}

QString statusTextStyle(bool ok)
{
    return ok ? successTextStyle() : errorTextStyle();
}

} // namespace uitokens
