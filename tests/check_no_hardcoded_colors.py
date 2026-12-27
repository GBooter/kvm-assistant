#!/usr/bin/env python3
# 门禁（【方案】§2.4/§7.3）：禁止 QML 页面硬编码十六进制色值，色值必须走 Tokens 单例。
# 白名单：components/Tokens.qml（唯一色值来源，镜像 uitokens.cpp）。
# 用法：python3 tests/check_no_hardcoded_colors.py [qml_root]   默认 src/qml
# 退出码：0=通过；1=发现硬编码色值。
import re, sys, pathlib

ROOT = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "src/qml").resolve()
WHITELIST = {"tokens.qml", "themepalette.qml"}  # basename(lower)：色值源 + 原生控件调色板镜像
PATTERN = re.compile(r'#[0-9a-fA-F]{6}\b|#[0-9a-fA-F]{3}\b')
violations = []

for f in sorted(ROOT.rglob("*.qml")):
    if f.name.lower() in WHITELIST:
        continue
    for lineno, line in enumerate(f.read_text(encoding="utf-8").splitlines(), 1):
        # 跳过纯注释行（// 起头）
        if line.lstrip().startswith("//"):
            continue
        # 去掉行尾注释
        code = line.split("//", 1)[0]
        if PATTERN.search(code):
            violations.append((f.relative_to(ROOT), lineno, code.strip()))

if violations:
    print("[FAIL] 发现 %d 处 QML 硬编码色值（应改用 Tokens.*）：" % len(violations))
    for rel, lineno, code in violations:
        print("  %s:%d  %s" % (rel, lineno, code))
    sys.exit(1)

print("[OK] 无硬编码色值（白名单：%s）" % ", ".join(sorted(WHITELIST)))
sys.exit(0)
