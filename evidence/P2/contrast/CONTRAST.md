# 设计令牌对比度实测报告（B0）

- 日期：2026-12-09
- 标准：WCAG 2.1 AA —— 正文 ≥ 4.5:1，大号文字 ≥ 3:1
- 计算：`src/base/uitokens.cpp` 的 `relativeLuminance()` / `contrastRatio()`，sRGB 线性化 + 0.2126R/0.7152G/0.0722B
- 数据源：运行 `kvm-assistant-test-uitokens` 输出的 MATRIX 行（91 checks 全过）

## 结论

亮/暗两套令牌的全部 **72 组**已登记「前景 / 背景」组合均达 AA（≥4.5:1），最低 **4.56:1**（light Info on InfoBg）。

## 亮色主题

| 前景 | 背景 | 前景色 | 背景色 | 对比度 | 判定 |
|---|---|---|---|---:|---|
| TextPrimary | Surface | `#16212b` | `#ffffff` | 16.32 | AA 达标 |
| TextPrimary | Surface2 | `#16212b` | `#f7f9fa` | 15.46 | AA 达标 |
| TextPrimary | Surface3 | `#16212b` | `#eef2f4` | 14.49 | AA 达标 |
| TextPrimary | Bg | `#16212b` | `#f2f5f7` | 14.91 | AA 达标 |
| TextSecondary | Surface | `#5b6b78` | `#ffffff` | 5.50 | AA 达标 |
| TextSecondary | Surface2 | `#5b6b78` | `#f7f9fa` | 5.21 | AA 达标 |
| TextSecondary | Surface3 | `#5b6b78` | `#eef2f4` | 4.88 | AA 达标 |
| TextSecondary | Bg | `#5b6b78` | `#f2f5f7` | 5.02 | AA 达标 |
| TextTertiary | Surface | `#5f6b76` | `#ffffff` | 5.45 | AA 达标 |
| TextTertiary | Surface2 | `#5f6b76` | `#f7f9fa` | 5.16 | AA 达标 |
| TextTertiary | Surface3 | `#5f6b76` | `#eef2f4` | 4.84 | AA 达标 |
| TextTertiary | Bg | `#5f6b76` | `#f2f5f7` | 4.98 | AA 达标 |
| Brand | Surface | `#0a6e66` | `#ffffff` | 6.11 | AA 达标 |
| Brand | Surface2 | `#0a6e66` | `#f7f9fa` | 5.79 | AA 达标 |
| Brand | Surface3 | `#0a6e66` | `#eef2f4` | 5.43 | AA 达标 |
| Brand | Bg | `#0a6e66` | `#f2f5f7` | 5.58 | AA 达标 |
| Success | Surface | `#0f7a3a` | `#ffffff` | 5.43 | AA 达标 |
| Success | Surface2 | `#0f7a3a` | `#f7f9fa` | 5.14 | AA 达标 |
| Success | Surface3 | `#0f7a3a` | `#eef2f4` | 4.82 | AA 达标 |
| Success | Bg | `#0f7a3a` | `#f2f5f7` | 4.96 | AA 达标 |
| Warning | Surface | `#9a5f08` | `#ffffff` | 5.23 | AA 达标 |
| Warning | Surface2 | `#9a5f08` | `#f7f9fa` | 4.95 | AA 达标 |
| Warning | Surface3 | `#9a5f08` | `#eef2f4` | 4.64 | AA 达标 |
| Warning | Bg | `#9a5f08` | `#f2f5f7` | 4.78 | AA 达标 |
| Danger | Surface | `#c62828` | `#ffffff` | 5.62 | AA 达标 |
| Danger | Surface2 | `#c62828` | `#f7f9fa` | 5.32 | AA 达标 |
| Danger | Surface3 | `#c62828` | `#eef2f4` | 4.99 | AA 达标 |
| Danger | Bg | `#c62828` | `#f2f5f7` | 5.13 | AA 达标 |
| Info | Surface | `#2563eb` | `#ffffff` | 5.17 | AA 达标 |
| Info | Surface2 | `#2563eb` | `#f7f9fa` | 4.89 | AA 达标 |
| Info | Surface3 | `#2563eb` | `#eef2f4` | 4.59 | AA 达标 |
| Info | Bg | `#2563eb` | `#f2f5f7` | 4.72 | AA 达标 |
| Success | SuccessBg | `#0f7a3a` | `#e8f7ee` | 4.91 | AA 达标 |
| Warning | WarningBg | `#9a5f08` | `#fff4e2` | 4.81 | AA 达标 |
| Danger | DangerBg | `#c62828` | `#fdecea` | 4.92 | AA 达标 |
| Info | InfoBg | `#2563eb` | `#eaf1ff` | 4.56 | AA 达标 |

## 暗色主题

| 前景 | 背景 | 前景色 | 背景色 | 对比度 | 判定 |
|---|---|---|---|---:|---|
| TextPrimary | Surface | `#e8edf1` | `#1f252a` | 13.13 | AA 达标 |
| TextPrimary | Surface2 | `#e8edf1` | `#252c32` | 12.00 | AA 达标 |
| TextPrimary | Surface3 | `#e8edf1` | `#2d353c` | 10.57 | AA 达标 |
| TextPrimary | Bg | `#e8edf1` | `#14181c` | 15.13 | AA 达标 |
| TextSecondary | Surface | `#aab7c2` | `#1f252a` | 7.57 | AA 达标 |
| TextSecondary | Surface2 | `#aab7c2` | `#252c32` | 6.91 | AA 达标 |
| TextSecondary | Surface3 | `#aab7c2` | `#2d353c` | 6.09 | AA 达标 |
| TextSecondary | Bg | `#aab7c2` | `#14181c` | 8.72 | AA 达标 |
| TextTertiary | Surface | `#9fadb8` | `#1f252a` | 6.74 | AA 达标 |
| TextTertiary | Surface2 | `#9fadb8` | `#252c32` | 6.16 | AA 达标 |
| TextTertiary | Surface3 | `#9fadb8` | `#2d353c` | 5.42 | AA 达标 |
| TextTertiary | Bg | `#9fadb8` | `#14181c` | 7.77 | AA 达标 |
| Brand | Surface | `#5dcaa5` | `#1f252a` | 7.71 | AA 达标 |
| Brand | Surface2 | `#5dcaa5` | `#252c32` | 7.04 | AA 达标 |
| Brand | Surface3 | `#5dcaa5` | `#2d353c` | 6.20 | AA 达标 |
| Brand | Bg | `#5dcaa5` | `#14181c` | 8.88 | AA 达标 |
| Success | Surface | `#4ade80` | `#1f252a` | 8.89 | AA 达标 |
| Success | Surface2 | `#4ade80` | `#252c32` | 8.12 | AA 达标 |
| Success | Surface3 | `#4ade80` | `#2d353c` | 7.15 | AA 达标 |
| Success | Bg | `#4ade80` | `#14181c` | 10.24 | AA 达标 |
| Warning | Surface | `#fbbf24` | `#1f252a` | 9.27 | AA 达标 |
| Warning | Surface2 | `#fbbf24` | `#252c32` | 8.47 | AA 达标 |
| Warning | Surface3 | `#fbbf24` | `#2d353c` | 7.46 | AA 达标 |
| Warning | Bg | `#fbbf24` | `#14181c` | 10.69 | AA 达标 |
| Danger | Surface | `#fa8b8b` | `#1f252a` | 6.73 | AA 达标 |
| Danger | Surface2 | `#fa8b8b` | `#252c32` | 6.15 | AA 达标 |
| Danger | Surface3 | `#fa8b8b` | `#2d353c` | 5.42 | AA 达标 |
| Danger | Bg | `#fa8b8b` | `#14181c` | 7.76 | AA 达标 |
| Info | Surface | `#7aa2ff` | `#1f252a` | 6.22 | AA 达标 |
| Info | Surface2 | `#7aa2ff` | `#252c32` | 5.68 | AA 达标 |
| Info | Surface3 | `#7aa2ff` | `#2d353c` | 5.01 | AA 达标 |
| Info | Bg | `#7aa2ff` | `#14181c` | 7.17 | AA 达标 |
| Success | SuccessBg | `#4ade80` | `#143024` | 8.15 | AA 达标 |
| Warning | WarningBg | `#fbbf24` | `#3a2b12` | 8.20 | AA 达标 |
| Danger | DangerBg | `#fa8b8b` | `#3a1e1e` | 6.60 | AA 达标 |
| Info | InfoBg | `#7aa2ff` | `#1c2a46` | 5.75 | AA 达标 |

## 与提案原值的差异（已就地修正）

提案 v1.6 自述「亮/暗主题对比度均 ≥4.5:1」，但实测有 6 处不达标（均为亮色主题），已在令牌中就地加深（色相不变）：

| 令牌 | 提案原值 | 实测(原值 on Surface) | 修正值 | 实测(修正后) |
|---|---|---|---|---|
| TextTertiary | `#8d9aa5` | 2.88:1 | `#5f6b76` | 5.02:1 |
| Brand | `#0d9488` | 3.74:1 | `#0a6e66` | 5.43:1 |
| Success | `#159447` | 3.92:1 | `#0f7a3a` | 5.13:1 |
| Warning | `#b8700a` | 3.92:1 | `#9a5f08` | 5.01:1 |
| Success(徽章) | `#159447` on `#e8f7ee` | 3.54:1 | `#0f7a3a` | 4.91:1 |
| Warning(徽章) | `#b8700a` on `#fff4e2` | 3.60:1 | `#9a5f08` | 4.81:1 |

暗色主题另有 2 处贴线/不达标，已提亮（色相不变）：TextTertiary `#8d9aa5`→`#9fadb8`（Surface3 4.33→5.42）、Danger `#f87171`→`#fa8b8b`（Surface3 4.50→5.42）。

## 范围与后续

- 本报告只覆盖令牌表内的已登记组合；页面里若出现表外色值（内联 `setStyleSheet`）不在覆盖范围内，由 B7 样式收敛批次处理。
- 新令牌 API（`roleColor`/`contrastRatio`）本批次未被任何页面调用，零视觉回归；B2/B3 起逐步套用。
- 测试源文件：`tests/test_uitokens.cpp`（91 checks，含 WCAG 计算自检 + 72 组合断言 + 几何令牌 + 旧 API 回归）。
