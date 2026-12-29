#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Écrit les recettes winget, Homebrew et AUR d'une version publiée.

    python3 packaging/stores.py 1.14.1 [SHA256SUMS]

Les empreintes viennent du fichier SHA256SUMS de la version, téléchargé si on ne le donne pas.
"""
import datetime
import pathlib
import re
import sys
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = "https://github.com/SimzyGit/Trait64"
ENGLISH = "Free chess database, analysis and training"

WINGET = {
    "": """PackageIdentifier: SimzyGit.Trait64
PackageVersion: {version}
DefaultLocale: en-US
ManifestType: version
ManifestVersion: 1.9.0
""",
    ".installer": """PackageIdentifier: SimzyGit.Trait64
PackageVersion: {version}
InstallerType: zip
NestedInstallerType: portable
NestedInstallerFiles:
  - RelativeFilePath: Trait64\\trait64.exe
    PortableCommandAlias: trait64
# Les bibliothèques sont à côté du programme : il se lance depuis son dossier.
ArchiveBinariesDependOnPath: true
MinimumOSVersion: 10.0.17763.0
ReleaseDate: {date}
Installers:
  - Architecture: x64
    InstallerUrl: {base}/Trait64-{version}-windows-x86_64.zip
    InstallerSha256: {windows}
ManifestType: installer
ManifestVersion: 1.9.0
""",
    ".locale.en-US": """PackageIdentifier: SimzyGit.Trait64
PackageVersion: {version}
PackageLocale: en-US
Publisher: SimzyGit
PublisherUrl: https://github.com/SimzyGit
PackageName: Trait64
PackageUrl: {repo}
License: AGPL-3.0-or-later
LicenseUrl: {repo}/blob/main/LICENSE
ShortDescription: {english}
Description: >-
  Chess game databases (PGN, ChessBase, SCID), Stockfish analysis, opening preparation and
  training, on your own machine. No account, no ads, no telemetry.
Tags:
  - chess
  - chess-database
  - pgn
  - stockfish
  - uci
ReleaseNotesUrl: {repo}/releases/tag/v{version}
ManifestType: defaultLocale
ManifestVersion: 1.9.0
""",
}

CASK = """# Le dépôt sert lui-même de « tap » : voir docs/STORES.md.
cask "trait64" do
  arch arm: "arm64", intel: "x86_64"

  version "{version}"
  sha256 arm:   "{mac_arm}",
         intel: "{mac_intel}"

  url "{repo}/releases/download/v#{{version}}/Trait64-#{{version}}-macos-#{{arch}}.dmg"
  name "Trait64"
  desc "{english}"
  homepage "{repo}"

  app "trait64.app"

  caveats <<~EOS
    Trait64 is not signed with an Apple certificate: the first time, right-click
    the application and choose Open.
  EOS
end
"""

PKGBUILD = """# Maintainer: SimzyGit
pkgname=trait64-bin
pkgver={version}
pkgrel=1
pkgdesc="{english} (AppImage build)"
arch=('x86_64' 'aarch64')
url="{repo}"
license=('AGPL-3.0-or-later')
depends=('glibc' 'libglvnd' 'libxkbcommon' 'fontconfig' 'freetype2' 'hicolor-icon-theme')
optdepends=('stockfish: analysis engine')
provides=('trait64')
conflicts=('trait64')
options=('!strip' '!debug')
source_x86_64=("$url/releases/download/v$pkgver/Trait64-$pkgver-linux-x86_64.AppImage")
source_aarch64=("$url/releases/download/v$pkgver/Trait64-$pkgver-linux-aarch64.AppImage")
sha256sums_x86_64=('{linux}')
sha256sums_aarch64=('{linux_arm}')

prepare() {{
  chmod +x "Trait64-$pkgver-linux-$CARCH.AppImage"
  "./Trait64-$pkgver-linux-$CARCH.AppImage" --appimage-extract > /dev/null
}}

package() {{
  install -d "$pkgdir/opt" "$pkgdir/usr/bin"
  cp -r squashfs-root "$pkgdir/opt/trait64"
  chmod -R u=rwX,go=rX "$pkgdir/opt/trait64"
  ln -s /opt/trait64/AppRun "$pkgdir/usr/bin/trait64"
  install -Dm644 squashfs-root/usr/share/applications/trait64.desktop -t "$pkgdir/usr/share/applications"
  install -Dm644 squashfs-root/usr/share/icons/hicolor/scalable/apps/trait64.svg \\
    -t "$pkgdir/usr/share/icons/hicolor/scalable/apps"
}}
"""


def srcinfo(pkgbuild: str) -> str:
    """Le .SRCINFO que demande AUR, tiré du PKGBUILD (celui-ci n'a ni fonction ni condition à évaluer)."""
    version = re.search(r"^pkgver=(.+)$", pkgbuild, re.M)[1]
    url = re.search(r'^url="(.+)"$', pkgbuild, re.M)[1]
    fill = lambda text: text.replace("$pkgver", version).replace("$url", url)
    lines = ["pkgbase = trait64-bin"]
    names = "pkgdesc pkgver pkgrel url arch license depends optdepends provides conflicts options " \
            "source_x86_64 sha256sums_x86_64 source_aarch64 sha256sums_aarch64"
    for name in names.split():
        value = re.search(rf"^{name}=(.+)$", pkgbuild, re.M)[1]
        for item in re.findall(r"""['"](.*?)['"]""", value) or [value]:
            lines.append(f"\t{name} = {fill(item)}")
    return "\n".join(lines) + "\n\npkgname = trait64-bin\n"


def main() -> None:
    version = sys.argv[1]
    if not re.fullmatch(r"\d+\.\d+\.\d+", version):
        sys.exit("Version attendue : 1.2.3 (les préversions ne vont pas dans les logithèques).")
    base = f"{REPO}/releases/download/v{version}"
    if len(sys.argv) > 2:
        sums = pathlib.Path(sys.argv[2]).read_text()
    else:
        with urllib.request.urlopen(f"{base}/SHA256SUMS", timeout=60) as reply:
            sums = reply.read().decode()
    known = {name.lstrip("*"): digest for digest, name in re.findall(r"^([0-9a-f]{64})\s+(\S+)$", sums, re.M)}
    digest = lambda suffix: known[f"Trait64-{version}-{suffix}"]
    values = {
        "version": version, "repo": REPO, "base": base, "english": ENGLISH, "date": datetime.date.today().isoformat(),
        "windows": digest("windows-x86_64.zip").upper(), "linux": digest("linux-x86_64.AppImage"),
        "linux_arm": digest("linux-aarch64.AppImage"), "mac_arm": digest("macos-arm64.dmg"),
        "mac_intel": digest("macos-x86_64.dmg"),
    }
    pkgbuild = PKGBUILD.format(**values)
    files = {f"packaging/winget/SimzyGit.Trait64{part}.yaml": text.format(**values) for part, text in WINGET.items()}
    files |= {"Casks/trait64.rb": CASK.format(**values), "packaging/aur/PKGBUILD": pkgbuild,
              "packaging/aur/.SRCINFO": srcinfo(pkgbuild)}
    for name, text in files.items():
        path = ROOT / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")
        print(name)


if __name__ == "__main__":
    main()
