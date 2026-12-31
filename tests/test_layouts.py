#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Une liste posée directement dans une mise en page passe par Rows, jamais par Repeater.

Avec Qt 6.4 (Debian 12, Ubuntu 24.04, AppImage), un Repeater dont une ligne disparaît laisse
la mise en page avec un pointeur mort jusqu'au prochain affichage : voir ui/Rows.qml. Un
nombre fixe de lignes ne craint rien.
"""
import pathlib
import re
import sys

ui = pathlib.Path(__file__).resolve().parent.parent / "ui"
LAYOUTS = {"ColumnLayout", "RowLayout", "GridLayout", "StackLayout"}
sources = {path.stem: path.read_text(encoding="utf-8") for path in sorted(ui.glob("*.qml"))}

# De quoi hérite chaque composant : la racine de son fichier, ou « component X: Y ».
base = {}
for name, text in sources.items():
    if root := re.search(r"^([A-Z]\w*)\s*\{", text, re.M):
        base[name] = root[1]
    for inline in re.finditer(r"component\s+(\w+)\s*:\s*([A-Z]\w*)", text):
        base.setdefault(inline[1], inline[2])


def is_layout(kind):
    for _ in range(8):
        if kind in LAYOUTS:
            return True
        kind = base.get(kind, "")
    return False


failed = 0
for name, text in sources.items():
    lines = text.split("\n")
    opened = []
    for number, line in enumerate(lines, 1):
        code = re.sub(r'"(\\.|[^"\\])*"|\'(\\.|[^\'\\])*\'|//.*', '""', line)
        for found in re.finditer(r"([A-Z]\w*)\s*(?:on [\w.]+\s*)?\{|\{|\}", code):
            if found[0] == "}":
                if opened:
                    opened.pop()
                continue
            kind = found[1] or ""
            if kind == "Repeater" and is_layout(next((k for k in reversed(opened) if k), "")):
                model = re.search(r"\bmodel\s*:\s*(\d+\b)?", "\n".join(lines[number - 1:number + 4]))
                if not (model and model[1]):
                    failed += 1
                    print(f"ui/{name}.qml:{number} : Repeater dans une mise en page, prendre Rows")
            opened.append(kind)
if failed:
    sys.exit(1)
print(f"{sum(t.count('Rows {') for t in sources.values())} listes dans une mise en page, toutes protégées")
