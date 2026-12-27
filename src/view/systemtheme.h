// 系统外观同步：读取 DDE Appearance1 的活动色与字体设置，驱动 QML Tokens 与 Qt 调色板/字体。
#ifndef SYSTEMTHEME_H
#define SYSTEMTHEME_H

#include <QColor>
#include <QObject>
#include <QString>

class SystemTheme : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QColor accentColor READ accentColor NOTIFY accentColorChanged)
    Q_PROPERTY(QColor darkAccentColor READ darkAccentColor NOTIFY accentColorChanged)
    Q_PROPERTY(QString fontFamily READ fontFamily NOTIFY fontChanged)
    Q_PROPERTY(qreal fontPointSize READ fontPointSize NOTIFY fontChanged)
    Q_PROPERTY(int fontPixelSize READ fontPixelSize NOTIFY fontChanged)
    Q_PROPERTY(QString monoFontFamily READ monoFontFamily NOTIFY fontChanged)

public:
    explicit SystemTheme(QObject *parent = nullptr);

    QColor accentColor() const { return m_accentColor; }
    QColor darkAccentColor() const { return m_darkAccentColor; }
    QString fontFamily() const { return m_fontFamily; }
    qreal fontPointSize() const { return m_fontPointSize; }
    int fontPixelSize() const { return m_fontPixelSize; }
    QString monoFontFamily() const { return m_monoFontFamily; }

    void refresh();

signals:
    void accentColorChanged();
    void fontChanged();

private slots:
    void onAppearanceChanged(const QString &ty, const QString &value);

private:
    void applyFontAndPalette();

    QColor m_accentColor;
    QColor m_darkAccentColor;
    QString m_fontFamily;
    qreal m_fontPointSize = 11.25;
    int m_fontPixelSize = 15;
    QString m_monoFontFamily;
};

#endif // SYSTEMTHEME_H
