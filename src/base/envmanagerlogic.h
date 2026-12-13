#ifndef ENVMANAGERLOGIC_H
#define ENVMANAGERLOGIC_H

// M1-⑦a 环境管家展示层纯逻辑：九卡结果 → 展示模型（标题/状态/详情/引导/动作文案）。
// 不依赖 QtWidgets 与 libvirt 句柄，可脱离 GUI 单测；颜色值仅作跨页面一致的常量使用。
// 判定逻辑仍归 EnvDetector，本模块只做「结果 → 文案与可用性」映射，不重新判定。

#include "base/envdetector.h"

#include <QString>
#include <QVector>

namespace envmgr {

struct CardView {
    env::Card card = env::Card::CpuVirt;
    env::State state = env::State::Red;
    QString title;
    QString stateText;
    QString detail;
    QString guidance;
    QString actionLabel;         // 空 = 无自动动作（只能按指引手动处理）
    bool actionEnabled = false;  // ⑦a 恒 false；后续批次按能力开启
};

QString cardTitle(env::Card card);
QString stateText(env::State state);
QString stateColor(env::State state);
QString guidanceText(env::Guidance guidance);
QString actionLabel(env::Guidance guidance);

// 通过项的一句中性复述（"硬件虚拟化已启用"等）。
//
// 为什么需要：检测器在通过时不返回 detail（"没问题"不需要解释），但九块是
// 3×3 定尺版式，留空的一行会让整块看起来"没加载完"。本函数只复述"该检查已
// 通过"，不新增任何判定；界面侧在 detail 为空且状态为 Green 时才回退到它，
// 真实 detail 永远优先。
QString passDetail(env::Card card);

// 保持输入顺序（即 §2.1.1 九项顺序），不增删卡片。
QVector<CardView> buildViews(const QVector<env::CardResult> &cards, bool actionsEnabled = false);

// "九项检测：正常 8 · 注意 0 · 需处理 1" / 全绿时 "九项检测全部正常"。
QString summaryText(const QVector<env::CardResult> &cards);

// "CPU 16 线程 · 内存 31.2 GiB"；池剩余空间由 poolText 逐条展示。
QString hostText(const env::HostInfo &info);
QString poolText(const env::PoolSpace &pool);

} // namespace envmgr

#endif // ENVMANAGERLOGIC_H
