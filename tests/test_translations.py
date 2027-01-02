#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Chaque phrase montrée au joueur doit être traduite dans les quatorze langues.

Le logiciel est écrit en français ; l'anglais vient de translations/en.json, cherché
par le texte source. Une phrase sans entrée retombe sur le français : l'interface
anglaise se met alors à parler français par endroits, et cela ne se voit qu'à l'usage.
Ce test lit les sources plutôt que l'intention, et nomme ce qui manque.
"""
import json
import pathlib
import re
import sys

root = pathlib.Path(__file__).resolve().parent.parent
translations = json.loads((root / "translations" / "en.json").read_text(encoding="utf-8"))

# Des noms de clés et des valeurs techniques traversent les mêmes appels que les
# phrases ; les traduire serait une erreur, pas un oubli.
TECHNICAL = {"reason", "known", "title", "ok", "PNG", "Smoke: save/load mismatch"}

# tr(...) en C++ et qsTr(...) en QML : ce sont les deux portes de la traduction.
SOURCES = {
    "app/*.cpp": (
        r'\btr\("((?:[^"\\]|\\.)*)"\s*[,)]',
        r'QT_TRANSLATE_NOOP\("\w+",\s*"((?:[^"\\]|\\.)*)"\)',
        # Le texte d'une exception part tel quel vers l'affichage, qui le traduit.
        r'runtime_error\("((?:[^"\\]|\\.)*)"\)',
        r'require\([^;]*?,\s*"((?:[^"\\]|\\.)*)"\s*\)',
    ),
    "libs/content/*.cpp": (r'\btr\("((?:[^"\\]|\\.)*)"\s*[,)]', r'status_ = "((?:[^"\\]|\\.)*)";'),
    "libs/updates/*.cpp": (r'\bfail\("((?:[^"\\]|\\.)*)"\)', r'message_ = "((?:[^"\\]|\\.)*)";', r'runtime_error\("((?:[^"\\]|\\.)*)"\)'),
    # qsTr("Annuler", "coup") : la clé devient « Annuler|coup ».
    "ui/*.qml": (r'qsTr\("((?:[^"\\]|\\.)*)"(?:\s*,\s*"([^"]*)")?\)',),
}


def wanted():
    for pattern, expressions in SOURCES.items():
        for path in sorted(root.glob(pattern)):
            text = path.read_text(encoding="utf-8")
            for expression in expressions:
                for found in re.findall(expression, text):
                    if isinstance(found, tuple):
                        found = found[0] + ("|" + found[1] if found[1] else "")
                    phrase = found.replace('\\"', '"').replace("\\n", "\n")
                    if re.search(r"[a-zA-Zà-ÿÀ-Ÿ]", phrase) and phrase not in TECHNICAL:
                        yield path.relative_to(root), phrase
    # Le catalogue des téléchargements : ses titres de bases et ses descriptions. Les noms
    # de joueurs et de moteurs restent tels quels.
    path = pathlib.Path("assets/content/catalog.json")
    for entry in json.loads((root / path).read_text(encoding="utf-8")):
        yield path, entry["description"]
        if " " in entry["license"]:
            yield path, entry["license"]
        if entry["kind"] != "engine" and not re.match("Collection PGN Mentor|La plus grande", entry["description"]):
            yield path, entry["title"]


# Toutes les phrases, avec les mêmes marques %1. Une langue marquée False retombe sur
# l'anglais pour une phrase manquante : seules ses marques comptent alors.
def catalogue(code):
    return json.loads((root / "translations" / f"{code}.json").read_text(encoding="utf-8"))
catalogues = {"anglaise": (translations, True), "espagnole": (catalogue("es"), True),
              "allemande": (catalogue("de"), True), "italienne": (catalogue("it"), False),
              "portugaise": (catalogue("pt"), True), "néerlandaise": (catalogue("nl"), False),
              "russe": (catalogue("ru"), True), "ukrainienne": (catalogue("uk"), False),
              "polonaise": (catalogue("pl"), True), "tchèque": (catalogue("cs"), True),
              "turque": (catalogue("tr"), True), "grecque": (catalogue("el"), False),
              "ouzbèke": (catalogue("uz"), True), "chinoise": (catalogue("zh"), False)}
failed = 0
for name, (catalogue, complete) in catalogues.items():
    missing = sorted({(str(path), phrase) for path, phrase in wanted() if phrase not in catalogue}) if complete else []
    for path, phrase in missing:
        print(f"{path}: pas de traduction {name} pour {phrase!r}", file=sys.stderr)
    marks = [phrase for phrase, text in catalogue.items()
             if sorted(re.findall(r"%\d|%n", phrase)) != sorted(re.findall(r"%\d|%n", text))]
    for phrase in marks:
        print(f"traduction {name} : les marques %n diffèrent pour {phrase!r}", file=sys.stderr)
    if missing or marks:
        print(f"\n{len(missing)} phrase(s) sans traduction {name}, {len(marks)} aux marques fausses.", file=sys.stderr)
        failed += 1
if failed:
    raise SystemExit(1)

print(f"{len(set(p for _, p in wanted()))} phrases, traduites en {len(catalogues)} langues, marques justes")
