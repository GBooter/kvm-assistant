#ifndef ELIDELABEL_H
#define ELIDELABEL_H

// 单行省略标签：文本超出宽度时右侧省略号，完整文本进 tooltip。
//
// 用途：环境管家九块的"一句结论"与"处理指引"，以及结论条里的宿主资源。
// 为什么不用 QLabel + wordWrap：换行会让块高随文案变化、整行排布跳动，
// 而块位是固定的 3×3，必须保证任意文案下几何不变。QLabel 本身不提供
// 单行省略，因此这里在 resize / 字体变化时用 QFontMetrics::elidedText
// 重新计算，并保持 sizePolicy 横向 Ignored，让布局把剩余宽度全给它。

#include <QLabel>
#include <QEvent>
#include <QFontMetrics>
#include <QResizeEvent>
#include <QSizePolicy>
#include <QString>

class ElideLabel : public QLabel
{
public:
    explicit ElideLabel(QWidget *parent = nullptr)
        : QLabel(parent)
    {
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        setTextFormat(Qt::PlainText);
        setWordWrap(false);
    }

    // tooltip 为空时默认用完整文本；传了则工具提示优先用传入内容
    // （例如"组件版本"需要展示带 epoch 的完整包名）。
    void setFullText(const QString &text, const QString &tooltip = QString())
    {
        m_full = text;
        m_tip = tooltip.isEmpty() ? text : tooltip;
        applyElide();
    }

    QString fullText() const { return m_full; }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QLabel::resizeEvent(event);
        applyElide();
    }

    void changeEvent(QEvent *event) override
    {
        QLabel::changeEvent(event);
        if (event->type() == QEvent::FontChange)
            applyElide();
    }

private:
    void applyElide()
    {
        if (m_full.isEmpty()) {
            QLabel::clear();
            setToolTip(QString());
            return;
        }
        const int avail = qMax(0, width());
        QLabel::setText(fontMetrics().elidedText(m_full, Qt::ElideRight, avail));
        setToolTip(m_tip);
    }

    QString m_full;
    QString m_tip;
};

#endif // ELIDELABEL_H
