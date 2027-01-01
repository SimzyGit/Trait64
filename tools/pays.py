#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Refait assets/names/pays.tsv : le nom de chaque pays dans les quinze langues.

    pip install babel && python3 tools/pays.py

Les noms viennent du CLDR d'Unicode ; ceux des quatre nations britanniques sont écrits ici.
"""
from babel import Locale

LANGUAGES = "fr en es de it pt nl ru uk tr el uz zh pl cs".split()
NOT_COUNTRIES = {"EU", "EZ", "UN", "ZZ", "QO", "XA", "XB"}
names = [Locale.parse(language).territories for language in LANGUAGES]
english = names[1]
rows = [[code] + [each.get(code) or english[code] for each in names]
        for code in sorted(english) if len(code) == 2 and code.isalpha() and code not in NOT_COUNTRIES]
rows += [line.split("|") for line in """GB-ENG|Angleterre|England|Inglaterra|England|Inghilterra|Inglaterra|Engeland|Англия|Англія|İngiltere|Αγγλία|Angliya|英格兰|Anglia|Anglie
GB-SCT|Écosse|Scotland|Escocia|Schottland|Scozia|Escócia|Schotland|Шотландия|Шотландія|İskoçya|Σκωτία|Shotlandiya|苏格兰|Szkocja|Skotsko
GB-WLS|Pays de Galles|Wales|Gales|Wales|Galles|País de Gales|Wales|Уэльс|Вельс|Galler|Ουαλία|Uels|威尔士|Walia|Wales
GB-NIR|Irlande du Nord|Northern Ireland|Irlanda del Norte|Nordirland|Irlanda del Nord|Irlanda do Norte|Noord-Ierland|Северная Ирландия|Північна Ірландія|Kuzey İrlanda|Βόρεια Ιρλανδία|Shimoliy Irlandiya|北爱尔兰|Irlandia Północna|Severní Irsko""".splitlines()]
assert all(len(row) == len(LANGUAGES) + 1 for row in rows)
with open("assets/names/pays.tsv", "w", encoding="utf-8") as out:
    for row in [["code"] + LANGUAGES] + rows:
        print(*row, sep="\t", file=out)
