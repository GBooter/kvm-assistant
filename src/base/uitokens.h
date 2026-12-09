#ifndef UITOKENS_H
#define UITOKENS_H

// P2-QSS 令牌（小范围试点）：把散落在各页面的语义状态色收敛到单一来源。
// 只覆盖“错误红 / 成功绿”两类高频用法（原界面共 26 处），不引入全局 QSS，
// 避免一次性替换引发主题切换回归。纯字符串函数，不依赖 Qt Widgets 或 DTK。

#include <QString>

namespace uitokens {

// 语义色（与现有界面保持一致，不擅自改视觉）：
//   error   = #c62828（由历史 #d9534f/#c43e3e 统一并加深，满足 WCAG AA 4.5:1）
//   success = #2e7d32
QString errorColor();
QString successColor();

// 直接给 QLabel::setStyleSheet 用的完整样式。
QString errorTextStyle();
QString successTextStyle();
QString statusTextStyle(bool ok);

} // namespace uitokens

#endif // UITOKENS_H
