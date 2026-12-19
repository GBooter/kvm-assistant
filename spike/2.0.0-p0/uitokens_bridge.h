// P0 spike：把 base/uitokens 的 roleColor/contrast 暴露给 QML 的轻量桥。
// 验证【方案】§2.4「Tokens 读 uitokens + 随主题重绑」可行的 C++ 契约形态。
// 产品实现应使用 QML 单例 Tokens.qml；此处仅验证 Q_PROPERTY + Q_INVOKABLE 通路。
#ifndef UITOKENS_BRIDGE_H
#define UITOKENS_BRIDGE_H

#include <QColor>
#include <QObject>
#include <QString>

class UITokensBridge : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY darkChanged)
    Q_PROPERTY(QString textPrimary READ textPrimary NOTIFY darkChanged)
    Q_PROPERTY(QString brand READ brand NOTIFY darkChanged)
    Q_PROPERTY(QString surface READ surface NOTIFY darkChanged)
    Q_PROPERTY(QString danger READ danger NOTIFY darkChanged)
    Q_PROPERTY(double contrast READ contrast NOTIFY darkChanged)
public:
    explicit UITokensBridge(QObject *parent = nullptr);

    bool dark() const;
    void setDark(bool value);

    QString textPrimary() const;
    QString brand() const;
    QString surface() const;
    QString danger() const;
    double contrast() const;

    Q_INVOKABLE QString roleColor(int roleInt) const;
    Q_INVOKABLE double wcagContrast(const QString &fg, const QString &bg) const;

signals:
    void darkChanged();

private:
    bool m_dark = false;
};

#endif // UITOKENS_BRIDGE_H
