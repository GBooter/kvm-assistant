#ifndef CONFIGGRID_H
#define CONFIGGRID_H

// 六个配置分节共用的两列栅格。
//
// 为什么不用 QFormLayout：原实现把同一个 form 拆成两段用（先 addLayout(form)
// 再 addRow 回同一个 form），后加的行被排到页面后面却仍按顶部表单的列宽对齐，
// 视觉上就是一堆东倒西歪的字段。栅格按行号排布，所有字段共用一条标签列，
// 跨分节的一致性由这个类统一保证——改一次，六个分节同时生效。
//
// 版式约定：
//   · 左列：字段标签，固定宽度（objectName = configFieldLabel）
//   · 右列：字段值 / 动作行 / 状态行 / 折叠说明
//   · 横跨两列：表格与整块内容——表格是分节的主体，不该被标签列挤到右边
//   · 块标题之间一条细分隔线，扫读时能看出一个分节里分几件事

#include <QList>
#include <QString>
#include <QWidget>

class QGridLayout;
class QLabel;

class ConfigGrid
{
public:
    // 说明与状态行的归属：与字段值列左边缘对齐，还是横跨两列。
    enum class Span {
        Value,  // 与字段值列左边缘对齐
        Full,   // 横跨两列
    };

    // 字段标签列宽度。六个分节共用同一个值，标签紧贴值列。
    static constexpr int kLabelWidth = 100;

    explicit ConfigGrid(QWidget *page);

    // 命名字段：标签在左列，控件在右列。控件保持自身宽度并靠左
    // （输入框、下拉框、按钮、复选框都走这条）。
    void addField(const QString &label, QWidget *field);
    // 同上，但控件占满值列：折行文字、带伸展的路径行走这条。
    void addFieldFilled(const QString &label, QWidget *field);
    // 值列内容：动作行、状态行、折叠说明等。
    void addValue(QWidget *widget, Span span = Span::Value);
    // 横跨两列的整块内容（表格等）。
    void addFull(QWidget *widget);
    // 块标题：第一个块之前不画分隔线（卡片顶部已有边，再一道就成了双线）。
    void addBlockTitle(const QString &title);
    // 折叠说明：默认收起成一行「说明」。
    void addNote(const QString &text, Span span = Span::Value);
    // 状态行：始终可见的动态文字（与折叠说明相对）。
    void addStatus(QLabel *label, Span span = Span::Value);
    // 动作行：一排按钮，尾部留白。返回容器便于追加控件。
    QWidget *addActionRow(const QList<QWidget *> &buttons, Span span = Span::Value);

    // 让某一行占满多余高度（表格用）。
    void setRowStretch(int row, int stretch);
    int lastRow() const { return m_row - 1; }
    QGridLayout *layout() const { return m_layout; }

private:
    QWidget *makeNoteBlock(const QString &text);

    QWidget *m_page = nullptr;
    QGridLayout *m_layout = nullptr;
    int m_row = 0;
    bool m_firstBlock = true;
};

#endif // CONFIGGRID_H
