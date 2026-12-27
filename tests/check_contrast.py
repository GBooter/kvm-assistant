#!/usr/bin/env python3
"""对比度门禁（阶段 3）：验证 Tokens.qml 语义色/文本色/派生色满足 WCAG 2.1 AA。

校验对象（从 Tokens.qml 实际定义解析，派生公式参数也解析，避免门禁与实现脱节）：
1) 语义色 success/warning/danger/info 作为文字色，对全部表面（pageBg/windowBg/surface/
   surface2/sidebar/chrome/menuBg）与其语义浅底（successBg/...）对比度 ≥ 4.5:1；
2) textPrimary/textSecondary/textTertiary 对全部表面 ≥ 4.5:1；
3) primaryBg（亮/暗两套，按 Tokens 的 Qt.darker(accent, k) 因子）上 inverseText（白字）
   ≥ 4.5:1，primaryBgHover（darker(primaryBg, k)）同样 ≥ 4.5:1；
4) 选中态 selectedFg 对 selectedBg / selectedBgHover ≥ 4.5:1（按 Tokens 的 mix/darker 参数）。

默认系统活动色取 #0081ff；暗色 accent = mix(accent, #ffffff, t)（t 由 Tokens 解析）。
用法：python3 tests/check_contrast.py [Tokens.qml]   默认 src/qml/components/Tokens.qml
退出码：0=通过；1=存在低于门槛的配色或解析失败。
"""
import pathlib
import re
import sys

TOKENS = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "src/qml/components/Tokens.qml")
AA = 4.5
DEFAULT_ACCENT = "#0081ff"


def srgb_to_lin(c):
    c /= 255.0
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def lum(h):
    h = h.lstrip("#")
    r, g, b = int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16)
    return 0.2126 * srgb_to_lin(r) + 0.7152 * srgb_to_lin(g) + 0.0722 * srgb_to_lin(b)


def contrast(a, b):
    la, lb = lum(a), lum(b)
    hi, lo = max(la, lb), min(la, lb)
    return (hi + 0.05) / (lo + 0.05)


def darker(h, factor):
    """模拟 Qt.darker（HSV value / factor）。"""
    h = h.lstrip("#")
    r, g, b = int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16)
    v = max(r, g, b) / 255.0
    if v <= 0:
        return "#000000"
    ratio = max(0.0, v / factor) / v
    return "#%02x%02x%02x" % (round(r * ratio), round(g * ratio), round(b * ratio))


def mix(a, b, t):
    ha, hb = a.lstrip("#"), b.lstrip("#")
    ca = [int(ha[i:i + 2], 16) for i in (0, 2, 4)]
    cb = [int(hb[i:i + 2], 16) for i in (0, 2, 4)]
    return "#%02x%02x%02x" % tuple(round(ca[i] + (cb[i] - ca[i]) * t) for i in range(3))


def prop_line(text, name):
    """取 `readonly property color <name>: <expr>` 的整行（expr 可能跨多行，接续到下一属性前）。"""
    m = re.search(r"readonly\s+property\s+color\s+%s\s*:\s*(.*)" % re.escape(name), text)
    if not m:
        return ""
    line = m.group(1).splitlines()[0]
    return line.strip()


def two_branch(text, name):
    """解析 `dark ? <A> : <B>` 两分支原文。"""
    line = prop_line(text, name)
    if not line:
        return None, None
    m = re.match(r"dark\s*\?\s*(.*?)\s*:\s*(.*)$", line)
    if not m:
        return None, None
    return m.group(1).strip(), m.group(2).strip()


def lit(expr):
    m = re.search(r'"(#[0-9a-fA-F]{6})"', expr or "")
    return m.group(1).lower() if m else None


def darker_factor(expr, default=None):
    m = re.search(r"Qt\.darker\s*\([^,]+,\s*([0-9.]+)\s*\)", expr or "")
    return float(m.group(1)) if m else default


def mix_args(expr):
    """解析 `mixColor(<a>, <b>, <t>)` → (a, b, t)。"""
    m = re.search(r"mixColor\s*\(([^,]+),([^,]+),([^)]+)\)", expr or "")
    if not m:
        return None
    try:
        return m.group(1).strip(), m.group(2).strip(), float(m.group(3))
    except ValueError:
        return None


def resolve_arg(arg, accent_hex):
    if arg in ("accent", "systemAccent", "brand"):
        return accent_hex
    lit_m = re.search(r'"(#[0-9a-fA-F]{6})"', arg or "")
    return lit_m.group(1).lower() if lit_m else None


def load_literals(text):
    """抽取 `dark ? "#xxxxxx" : "#yyyyyy"` 字面量令牌。"""
    pat = re.compile(
        r'readonly\s+property\s+color\s+(\w+)\s*:\s*dark\s*\?\s*"(#[0-9a-fA-F]{6})"\s*:\s*"(#[0-9a-fA-F]{6})"')
    out = {}
    for m in pat.finditer(text):
        out[m.group(1)] = {"dark": m.group(2).lower(), "light": m.group(3).lower()}
    return out


def main():
    text = TOKENS.read_text(encoding="utf-8")
    tok = load_literals(text)
    fails = []

    def need(cond, msg):
        if not cond:
            fails.append(msg)

    # 解析暗色 accent 的调光比例：dark ? mixColor(systemAccent, "#ffffff", t) : systemAccent
    accent_dark_expr, accent_light_expr = two_branch(text, "accent")
    accent_mix = mix_args(accent_dark_expr)
    accent_light = resolve_arg(accent_light_expr or "", DEFAULT_ACCENT) or DEFAULT_ACCENT
    if accent_mix and accent_mix[0] == "systemAccent":
        accent_dark = mix(accent_light, resolve_arg(accent_mix[1], DEFAULT_ACCENT) or "#ffffff",
                          accent_mix[2])
    else:
        accent_dark = accent_light
        fails.append("无法解析 accent 暗色派生公式：%r" % accent_dark_expr)

    surfaces = ["pageBg", "windowBg", "surface", "surface2", "sidebar", "chrome", "menuBg"]
    for s in surfaces:
        need(s in tok, "Tokens.qml 缺少表面令牌 %s" % s)
    if fails:
        for f in fails:
            print("[FAIL] " + f)
        return 1

    for mode in ("light", "dark"):
        # 1) 语义色
        for sem in ("success", "warning", "danger", "info"):
            fg = tok[sem][mode]
            for s in surfaces:
                c = contrast(fg, tok[s][mode])
                need(c >= AA, "[%s] %s(%s) on %s(%s) = %.2f < %.1f"
                     % (mode, sem, fg, s, tok[s][mode], c, AA))
            bgname = sem + "Bg"
            if bgname in tok:
                c = contrast(fg, tok[bgname][mode])
                need(c >= AA, "[%s] %s(%s) on %s(%s) = %.2f < %.1f"
                     % (mode, sem, fg, bgname, tok[bgname][mode], c, AA))

        # 2) 文本色
        for t in ("textPrimary", "textSecondary", "textTertiary"):
            fg = tok[t][mode]
            for s in surfaces:
                c = contrast(fg, tok[s][mode])
                need(c >= AA, "[%s] %s(%s) on %s(%s) = %.2f < %.1f"
                     % (mode, t, fg, s, tok[s][mode], c, AA))

    # 3) 主按钮 primaryBg 上白字（按 Tokens 定义中的 darker 因子）
    pb_dark_expr, pb_light_expr = two_branch(text, "primaryBg")
    pb_light = darker(accent_light, darker_factor(pb_light_expr, 1.0))
    pb_dark = darker(accent_dark, darker_factor(pb_dark_expr, 1.0))
    hover_expr = prop_line(text, "primaryBgHover")
    hover_k = darker_factor(hover_expr, 1.0)
    for mode, pb in (("light", pb_light), ("dark", pb_dark)):
        c = contrast(pb, "#ffffff")
        need(c >= AA, "[%s] primaryBg(%s) 上 inverseText = %.2f < %.1f" % (mode, pb, c, AA))
        c2 = contrast(darker(pb, hover_k), "#ffffff")
        need(c2 >= AA, "[%s] primaryBgHover 上 inverseText = %.2f < %.1f" % (mode, c2, AA))

    # 4) 选中态 selectedFg 对 selectedBg / selectedBgHover（按 Tokens 的 mix/darker 参数）
    sf_dark_expr, sf_light_expr = two_branch(text, "selectedFg")
    sb_dark_expr, sb_light_expr = two_branch(text, "selectedBg")
    sbh_dark_expr, sbh_light_expr = two_branch(text, "selectedBgHover")

    def sel_bg(expr, surface_hex, accent_hex):
        m = mix_args(expr)
        if m and m[0] == "surface":
            return mix(surface_hex, accent_hex, m[2])
        return None

    sel_light_bg = sel_bg(sb_light_expr, tok["surface"]["light"], accent_light)
    sel_light_hover = sel_bg(sbh_light_expr, tok["surface"]["light"], accent_light)
    sel_light_fg = darker(accent_light, darker_factor(sf_light_expr, 1.38))
    sel_dark_bg = sel_bg(sb_dark_expr, tok["surface"]["dark"], accent_dark)
    sel_dark_hover = sel_bg(sbh_dark_expr, tok["surface"]["dark"], accent_dark)
    sfd = mix_args(sf_dark_expr)
    if sfd and sfd[0] == "accent":
        sel_dark_fg = mix(accent_dark, resolve_arg(sfd[1], accent_light) or "#ffffff", sfd[2])
    else:
        sel_dark_fg = None

    for mode, fg, bg, hover in (
        ("light", sel_light_fg, sel_light_bg, sel_light_hover),
        ("dark", sel_dark_fg, sel_dark_bg, sel_dark_hover),
    ):
        if fg is None or bg is None or hover is None:
            need(False, "[%s] 无法解析选中态派生公式" % mode)
            continue
        c = contrast(fg, bg)
        need(c >= AA, "[%s] selectedFg(%s) on selectedBg(%s) = %.2f < %.1f" % (mode, fg, bg, c, AA))
        c2 = contrast(fg, hover)
        need(c2 >= AA, "[%s] selectedFg(%s) on selectedBgHover(%s) = %.2f < %.1f"
             % (mode, fg, hover, c2, AA))

    if fails:
        print("[FAIL] Tokens 对比度门禁未通过（%d 项）：" % len(fails))
        for f in fails:
            print("  " + f)
        return 1
    print("[OK] Tokens 对比度门禁通过（AA ≥ %.1f:1，亮/暗 × 表面/语义底/主按钮/选中态）" % AA)
    return 0


if __name__ == "__main__":
    sys.exit(main())
