#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Les réglages et les éléments de l'état que l'interface lit existent-ils ?

QML ne dit rien d'un nom inconnu : il vaut « undefined », et la couleur, l'orientation ou le
libellé qui en dépend est faux en silence.
"""
import pathlib
import re
import sys

root = pathlib.Path(__file__).resolve().parent.parent


def body(file, start):
    text = (root / file).read_text(encoding="utf-8")
    return text[text.index(start):].split("\n}\n")[0]


def names(text):
    return set(re.findall(r'"(\w+)"', text))


settings = names(body("app/appearance.cpp", "QVariantMap Controller::preferences() const"))
state = names("".join(body("app/controller.cpp", start) for start in ("void Controller::refresh(bool content)", "void Controller::refreshClock()")
                      if start in (root / "app/controller.cpp").read_text(encoding="utf-8")))
state |= set(re.findall(r'(?:state_|stateObject_->insert\(|publish\()\[?"(\w+)"', "".join(
    file.read_text(encoding="utf-8") for file in (root / "app").glob("*.cpp"))))
own = {"value", "keys", "insert", "hasOwnProperty"}

unknown = []
for file in sorted((root / "ui").glob("*.qml")):
    text = file.read_text(encoding="utf-8")
    watched = {r"(?:controller|backend)\.preferences": settings, r"(?:controller|backend)\.state": state}
    for name in ("p", "prefs"):
        if re.search(rf"property var {name}: (?:[\w.]*preferences|owner\.p)\b", text):
            watched[rf"(?:root\.|(?<![\w.])){name}"] = settings
    for where, known in watched.items():
        for found in re.finditer(where + r"\.(\w+)", text):
            if found[1] not in known | own:
                unknown.append(f"ui/{file.name}:{text.count(chr(10), 0, found.start()) + 1} : {found[0]}")

for line in unknown:
    print("inconnu —", line)
print(f"{len(settings)} réglages, {len(state)} éléments d'état")
sys.exit(1 if unknown else 0)
