#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
set -euo pipefail
trait64_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
trait64_build="${1:-${trait64_root}/build}"
trait64_version="${2:?Semantic version required}"
trait64_stage="${trait64_build}/appimage"
mkdir -p "${trait64_stage}/tools" "${trait64_stage}/AppDir"
cd "${trait64_stage}/tools"
# Les empreintes ci-dessous fixent les binaires exacts qui ont été relus : c'est le seul
# garde-fou, et il suffit. Amont ne publie que l'étiquette « continuous » et remplace ses
# actifs à chaque reconstruction, en supprimant les précédents ; épingler l'identifiant
# d'actif n'apportait donc aucune reproductibilité, mais faisait échouer la construction
# par un 404 à chaque republication. En cas de republication, relire les binaires publiés
# puis reporter les empreintes que le message d'erreur affiche.
download_tool() {
    local repository="$1" name="$2"
    curl --fail --location --retry 3 \
        "https://github.com/${repository}/releases/download/continuous/${name}" -o "${name}"
}
trait64_arch="$(uname -m)"
download_tool linuxdeploy/linuxdeploy "linuxdeploy-${trait64_arch}.AppImage"
download_tool linuxdeploy/linuxdeploy-plugin-qt "linuxdeploy-plugin-qt-${trait64_arch}.AppImage"
cat > SHA256SUMS <<'HASHES'
36afdc02a991409fc418c110ecc23b1d0e89b792b437551d64a165c585efb0a1  linuxdeploy-x86_64.AppImage
cfc1055b2b9dbc08412b579f20990b7b41a17b61beaa5847dc9477c96c9e9617  linuxdeploy-plugin-qt-x86_64.AppImage
25703f02796c400e02126d3caa844048f6bc9701e38a723e3f2644346ecec287  linuxdeploy-aarch64.AppImage
d5b5a9020065cefda8c7af7c9500f686b23640eac50c88201a81752c6ee2e49c  linuxdeploy-plugin-qt-aarch64.AppImage
HASHES
if ! grep -- "-${trait64_arch}\." SHA256SUMS | sha256sum --check; then
    echo "Les outils publiés ne correspondent plus aux empreintes relues." >&2
    echo "Empreintes observées, à reporter ci-dessus après relecture d'amont :" >&2
    sha256sum ./*.AppImage >&2
    exit 1
fi
chmod +x ./*.AppImage
DESTDIR="${trait64_stage}/AppDir" cmake --install "${trait64_build}" --prefix /usr
# Le module sonore n'a qu'une dépendance, le client PulseAudio (que PipeWire sert aussi),
# embarquée avec lui. linuxdeploy le dépose dans usr/lib, à côté de ses bibliothèques.
trait64_sound="${trait64_stage}/t64sound.so"
mv "${trait64_stage}/AppDir/usr/lib/trait64/t64sound.so" "${trait64_sound}"
rmdir "${trait64_stage}/AppDir/usr/lib/trait64"
export QMAKE=/usr/bin/qmake6
# Les fenêtres « Ouvrir » et « Enregistrer » de Qt prennent ce module sans l'annoncer dans
# un fichier QML lisible : l'outil ne le voit pas, on le lui nomme.
mkdir -p "${trait64_stage}/qml"
printf 'import QtQuick\nimport Qt.labs.folderlistmodel\nItem {}\n' > "${trait64_stage}/qml/Modules.qml"
export QML_SOURCES_PATHS="${trait64_root}/ui:${trait64_stage}/qml"
export EXTRA_QT_MODULES='svg;sql'
export EXTRA_PLATFORM_PLUGINS='libqoffscreen.so;libqwayland-egl.so;libqwayland-generic.so'
export APPIMAGE_EXTRACT_AND_RUN=1
export VERSION="${trait64_version}"
export OUTPUT="${trait64_build}/Trait64-${trait64_version}-linux-${trait64_arch}.AppImage"
# Preserve distribution copyright notices and precise package/source versions for the bundled shared libraries.
mkdir -p "${trait64_stage}/AppDir/usr/share/doc/trait64/runtime-licenses"
cp "${trait64_root}/packaging/APPIMAGE-NOTICE.md" "${trait64_stage}/AppDir/usr/share/doc/trait64/"
# Le lanceur vérifie la glibc et les bibliothèques du système avant de démarrer, et dit
# en clair ce qui manque : voir packaging/AppRun.
"./linuxdeploy-${trait64_arch}.AppImage" --appdir "${trait64_stage}/AppDir" --library "${trait64_sound}" --desktop-file "${trait64_root}/assets/trait64.desktop" --icon-file "${trait64_root}/assets/trait64.svg" --custom-apprun "${trait64_root}/packaging/AppRun" --plugin qt
# Sans ce module, la fenêtre « Ouvrir » de Qt ferme le programme : ne jamais publier sans lui.
test -e "${trait64_stage}/AppDir/usr/qml/Qt/labs/folderlistmodel/qmldir"
python3 "${trait64_root}/packaging/runtime-sources.py" "${trait64_stage}/AppDir"
"./linuxdeploy-${trait64_arch}.AppImage" --appdir "${trait64_stage}/AppDir" --output appimage
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software "${OUTPUT}" --smoke-test
