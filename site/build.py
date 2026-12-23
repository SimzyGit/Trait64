#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Bâtit le site : build.py <dossier de sortie> [publication.json]

publication.json est la réponse de l'API GitHub pour la dernière version. Sans elle, les
boutons mènent à la page des versions."""
import json
import re
import shutil
import sys
from html import escape
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
URL = "https://simzygit.github.io/Trait64/"
REPO = "https://github.com/SimzyGit/Trait64"
SUFFIXES = {"windows": "windows-x86_64.zip", "macos": "macos-arm64.dmg",
            "android": "android-arm64.apk", "linux": "linux-x86_64.AppImage"}
INSTALL = "curl -fsSL https://raw.githubusercontent.com/SimzyGit/Trait64/main/install.sh | bash"
# La partie de l'Opéra avant 16.Db8+, une ligne de texte par rangée.
POSITION = ["....kb.r", "p..n.ppp", "....q...", "....p.B.", "....P...", ".Q......", "PPP..PPP", "..KR...."]


def board(text):
    names = text["pieces"]
    cells = []
    for row, line in enumerate(POSITION):
        for column, piece in enumerate(line):
            square = "abcdefgh"[column] + str(8 - row)
            shade = "dark" if (row + column) % 2 else "light"
            label, image = square, ""
            if piece != ".":
                side = "w" if piece.isupper() else "b"
                label += f", {names[piece.upper()]} {names[side]}" if names["w"] == "blanc" \
                    else f", {names[side]} {names[piece.upper()]}"
                image = f'<img src="{{base}}pieces/{side}{piece.upper()}.svg" alt="" width="45" height="45">'
            cells.append(f'<button type="button" class="{shade}" data-square="{square}" aria-label="{label}">{image}</button>')
    return "".join(cells)


def page(t, release, base):
    def e(value):
        if t["lang"] == "fr":  # espaces insécables devant la ponctuation double
            value = re.sub(r" (?=[;:!?»])|(?<=«) ", "\u00a0", value)
        return escape(value, quote=True)

    version = release.get("tag_name", "").lstrip("v")
    assets = {system: next((a for a in release.get("assets", []) if a["name"].endswith(end)), None)
              for system, end in SUFFIXES.items()}

    def link(system):
        return assets[system]["browser_download_url"] if assets[system] else REPO + "/releases/latest"

    def image(name, alt, width, height, lazy=True):
        file = name if t["lang"] == "fr" else name + "-en"
        return (f'<img src="{base}img/{file}.png" alt="{e(alt)}" width="{width}" height="{height}"'
                + (' loading="lazy"' if lazy else "") + ">")

    tabs = "".join(f'<button type="button" role="tab" id="tab-{key}" aria-controls="panel-{key}">{e(name)}</button>'
                   for key, name, _ in t["features"])
    panels = "".join(f'<div class="panel" id="panel-{key}"><h3>{e(name)}</h3><p>{e(text)}</p>'
                     f'{image(key, name, 1600, 1000, i > 0)}</div>'
                     for i, (key, name, text) in enumerate(t["features"]))
    phones = "".join(f"<figure>{image(key, name, 390, 780)}<figcaption>{e(name)}</figcaption></figure>"
                     for key, name in t["phones"])
    head, *rows = t["compare"]
    table = "<thead><tr>" + "".join(f'<th scope="col">{e(c)}</th>' if c else "<td></td>" for c in head) + "</tr></thead><tbody>"
    for name, *values in rows:
        table += f'<tr><th scope="row">{e(name)}</th>' + "".join(
            f'<td class="{v}">{e(t["values"][v])}</td>' for v in values) + "</tr>"
    systems = ""
    for system, (name, help_text) in t["systems"].items():
        size = f' <span>{round(assets[system]["size"] / 1e6)} {"Mo" if t["lang"] == "fr" else "MB"}</span>' if assets[system] else ""
        systems += (f'<li data-system="{system}"><h3>{name}</h3><p>{e(help_text)}</p>'
                    f'<a class="button" href="{link(system)}">{e(t["download_for"])} {name}{size}</a></li>')
    faq = "".join(f"<details><summary>{e(q)}</summary><p>{e(a)}</p></details>" for q, a in t["faq"])
    other = "en/" if t["lang"] == "fr" else "../"
    canonical = URL + ("" if t["lang"] == "fr" else "en/")
    about = {"@context": "https://schema.org", "@type": "SoftwareApplication", "name": "Trait64",
             "applicationCategory": "GameApplication", "operatingSystem": "Windows, macOS, Linux, Android",
             "description": t["description"], "url": canonical, "license": "https://www.gnu.org/licenses/agpl-3.0.html",
             "offers": {"@type": "Offer", "price": "0", "priceCurrency": "EUR"}}
    if version:
        about["softwareVersion"] = version
    p = t["puzzle"]
    words = {k: p[k] for k in ("start", "good", "wrong", "done", "hint", "again")}
    words |= {"copied": t["copied"], "copy": t["copy"], "base": base}
    return f"""<!doctype html>
<html lang="{t['lang']}">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{e(t['title'])}</title>
<meta name="description" content="{e(t['description'])}">
<link rel="canonical" href="{canonical}">
<link rel="alternate" hreflang="fr" href="{URL}">
<link rel="alternate" hreflang="en" href="{URL}en/">
<link rel="alternate" hreflang="x-default" href="{URL}en/">
<meta property="og:type" content="website">
<meta property="og:title" content="{e(t['title'])}">
<meta property="og:description" content="{e(t['description'])}">
<meta property="og:url" content="{canonical}">
<meta property="og:image" content="{URL}img/social-preview.png">
<meta name="twitter:card" content="summary_large_image">
<meta name="theme-color" content="#dfe5ea">
<link rel="icon" href="{base}img/trait64.svg" type="image/svg+xml">
<link rel="preload" href="{base}fonts/plex-bold.woff2" as="font" type="font/woff2" crossorigin>
<link rel="stylesheet" href="{base}style.css">
<script type="application/ld+json">{json.dumps(about, ensure_ascii=False)}</script>
</head>
<body>
<a class="skip" href="#contenu">{e(t['skip'])}</a>
<header>
<a class="brand" href="./"><img src="{base}img/trait64.svg" alt="" width="36" height="36">Trait64</a>
<nav>{"".join(f'<a href="{href}">{e(name)}</a>' for href, name in t['nav'])}<a href="{other}" hreflang="{'en' if t['lang'] == 'fr' else 'fr'}" lang="{'en' if t['lang'] == 'fr' else 'fr'}">{t['other']}</a></nav>
</header>
<main id="contenu">
<section class="hero">
<div class="pitch">
<h1>{e(t['h1'])}</h1>
<p class="lead">{e(t['lead'])}</p>
<p class="actions"><a class="button big" id="mine" href="#telecharger" data-for="{e(t['download_for'])}">{e(t['download'])}</a>
<a href="#telecharger">{e(t['all_systems'])}</a></p>
{f'<p class="version">{e(t["version"])} {version}</p>' if version else ''}
</div>
<div class="puzzle">
<div class="board" id="board" role="group" aria-label="{e(p['label'])}">{board(p).replace('{base}', base)}</div>
<div class="turn"><p id="said" role="status"><i></i><span>{e(p['start'])}</span></p><button type="button" id="hint" hidden>{e(p['hint'])}</button></div>
</div>
</section>
<section id="fonctions">
<h2>{e(t['features_title'])}</h2>
<div class="tabs" role="tablist" aria-label="{e(t['features_title'])}" hidden>{tabs}</div>
{panels}
</section>
<section class="phone">
<div><h2>{e(t['phone_title'])}</h2><p>{e(t['phone_text'])}</p></div>
<div class="phones" tabindex="0" role="group" aria-label="{e(t['phone_title'])}">{phones}</div>
</section>
<section id="comparer">
<h2>{e(t['compare_title'])}</h2>
<div class="scroll" tabindex="0" role="group" aria-label="{e(t['compare_title'])}"><table>{table}</tbody></table></div>
<p>{e(t['compare_text'])} <a href="{REPO}/blob/main/docs/COMPARISON.md">{e(t['compare_link'])}</a>.</p>
</section>
<section id="telecharger">
<h2>{e(t['get_title'])}</h2>
<p>{e(t['get_text'])}</p>
<ul class="systems">{systems}</ul>
<div class="terminal"><p>{e(t['terminal'])}</p><code id="command">{INSTALL}</code><button type="button" id="copy" hidden>{e(t['copy'])}</button></div>
<p><a href="{REPO}/releases/latest">{e(t['deb'])}</a></p>
</section>
<section>
<h2>{e(t['faq_title'])}</h2>
<div class="faq">{faq}</div>
</section>
</main>
<footer><nav>{"".join(f'<a href="{href}">{e(name)}</a>' for href, name in t['footer'])}</nav><p>{e(t['privacy'])}</p></footer>
<script>const TEXT = {json.dumps(words, ensure_ascii=False)}</script>
<script src="{base}site.js"></script>
</body>
</html>
"""


def main():
    out = Path(sys.argv[1])
    release = json.loads(Path(sys.argv[2]).read_text(encoding="utf-8")) if len(sys.argv) > 2 else {}
    texts = {lang: json.loads((HERE / f"{lang}.json").read_text(encoding="utf-8")) for lang in ("fr", "en")}
    for folder in ("img", "pieces", "en"):
        (out / folder).mkdir(parents=True, exist_ok=True)
    (out / "index.html").write_text(page(texts["fr"], release, ""), encoding="utf-8")
    (out / "en/index.html").write_text(page(texts["en"], release, "../"), encoding="utf-8")
    for name in ("style.css", "site.js"):
        shutil.copy(HERE / name, out)
    shutil.copytree(HERE / "fonts", out / "fonts", dirs_exist_ok=True)
    shutil.copy(ROOT / "assets/fonts/OFL-IBM-Plex.txt", out / "fonts")
    shutil.copy(ROOT / "assets/trait64.svg", out / "img")
    shutil.copy(ROOT / "docs/social-preview.png", out / "img")
    for piece in {p for line in POSITION for p in line if p != "."}:
        shutil.copy(ROOT / f"assets/pieces/cburnett/{'w' if piece.isupper() else 'b'}{piece.upper()}.svg", out / "pieces")
    for key in [f[0] for f in texts["fr"]["features"]] + [p[0] for p in texts["fr"]["phones"]]:
        for end in ("", "-en"):
            shutil.copy(ROOT / f"docs/screenshots/{key}{end}.png", out / "img")
    (out / "sitemap.xml").write_text(
        '<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">'
        f"<url><loc>{URL}</loc></url><url><loc>{URL}en/</loc></url></urlset>\n", encoding="utf-8")


if __name__ == "__main__":
    main()
