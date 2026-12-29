# SPDX-License-Identifier: AGPL-3.0-or-later
"""L'index des portraits, assets/names/portraits.tsv, tiré de Wikidata (CC0).

Un joueur par ligne : nom, identifiant FIDE, naissance, décès, « G » pour un grand maître, fichier
de Wikimedia Commons. Les joueurs sans photo n'y sont que s'ils pourraient passer pour un autre :
« Carlsen,M » ne doit désigner personne tant que deux joueurs s'appellent ainsi.

    python3 tools/portraits.py            relance les trois requêtes (une minute environ)
    python3 tools/portraits.py dossier    relit les réponses déjà rangées dans ce dossier
"""
import collections
import pathlib
import re
import sys
import time
import unicodedata
import urllib.parse
import urllib.request

PLAYER = "{?p wdt:P106 wd:Q10873124} UNION {?p wdt:P1440 []}"
QUERIES = {
    "photos": "SELECT ?p (SAMPLE(?i) AS ?image) (SAMPLE(?f) AS ?fide) (SAMPLE(?b) AS ?born) (SAMPLE(?d) AS ?died) "
              "WHERE { " + PLAYER + " ?p wdt:P31 wd:Q5; wdt:P18 ?i. OPTIONAL{?p wdt:P1440 ?f} "
              "OPTIONAL{?p wdt:P569 ?x BIND(YEAR(?x) AS ?b)} OPTIONAL{?p wdt:P570 ?y BIND(YEAR(?y) AS ?d)} } GROUP BY ?p",
    "names": 'SELECT DISTINCT ?p ?l WHERE { ' + PLAYER + ' ?p rdfs:label ?l FILTER(LANG(?l)="en") }',
    "titles": "SELECT ?p WHERE { ?p wdt:P2962 wd:Q105269 }",
}


def rows(name, folder):
    if folder:
        text = (folder / f"{name}.tsv").read_text(encoding="utf-8")
    else:
        request = urllib.request.Request(
            "https://query.wikidata.org/sparql?" + urllib.parse.urlencode({"query": QUERIES[name]}),
            headers={"User-Agent": "Trait64-portraits/1.0", "Accept": "text/tab-separated-values"})
        text = urllib.request.urlopen(request, timeout=90).read().decode("utf-8")
        time.sleep(3)
    for line in text.splitlines()[1:]:
        cells = line.split("\t")
        yield cells[0].rsplit("/", 1)[-1].rstrip(">"), cells[1:]


def plain(cell):
    return re.sub(r'^"|"(@[a-z-]+|\^\^.*)?$', "", cell)


def words(name):
    letters = name.lower().translate(str.maketrans({"ø": "o", "ł": "l", "đ": "d", "ð": "d", "ı": "i", "ß": "ss", "æ": "ae", "þ": "th"}))
    bare = "".join(c for c in unicodedata.normalize("NFD", letters) if not unicodedata.combining(c))
    return re.findall(r"[a-z]+", bare)


def confusions(name):
    """Tout ce que « Nom,I » peut lire dans ce nom."""
    parts = words(name)
    return {(a, b[0]) for i, a in enumerate(parts) if len(a) > 1 for j, b in enumerate(parts) if i != j}


def main():
    folder = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else None
    names = {p: plain(c[0]) for p, c in rows("names", folder)}
    masters = {p for p, _ in rows("titles", folder)}
    photos = {p: c for p, c in rows("photos", folder) if words(names.get(p, ""))}
    taken = collections.Counter(k for p in photos for k in confusions(names[p]))
    lines = []
    for player, name in names.items():
        photo = photos.get(player)
        if not photo and not any(k in taken for k in confusions(name)):
            continue
        image, fide, born, died = photo[:4] if photo else ("", "", "", "")
        file = urllib.parse.unquote(image.rsplit("/", 1)[-1].rstrip(">"))
        lines.append("\t".join((name, plain(fide), plain(born), plain(died), "G" if player in masters else "", file)))
    target = pathlib.Path(__file__).resolve().parent.parent / "assets/names/portraits.tsv"
    target.write_text("\n".join(sorted(lines)) + "\n", encoding="utf-8")
    print(f"{len(photos)} portraits, {len(lines) - len(photos)} homonymes, {target.stat().st_size // 1024} Ko")


if __name__ == "__main__":
    main()
