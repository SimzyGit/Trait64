#!/bin/bash
# Refait les captures du README (français et anglais) dans docs/screenshots.
#   tools/captures.sh build/trait64 parties.pgn [nom…]
# Les parties : https://www.pgnmentor.com/players/Carlsen.zip, par exemple.
set -euo pipefail
program=$(realpath "$1") games=$(realpath "$2"); shift 2
only=" $* "
out=$(cd "$(dirname "$0")/.." && pwd)/docs/screenshots
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
export QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software XDG_CONFIG_HOME="$work/config"
export T64_SCREENSHOT_WIDTH=1600 T64_SCREENSHOT_HEIGHT=1000
game=${GAME:-1516:16}

# La bibliothèque se remplit une fois ; chaque capture en prend une copie.
mkdir "$work/base"
T64_SCREENSHOT_DATA="$work/base" T64_SCREENSHOT_IMPORT="$games" T64_SCREENSHOT="$work/import.png" "$program" --smoke-test >/dev/null 2>&1

one() { # langue nom page variables…
    local language=$1 name=$2 page=$3 data; shift 3
    [ "$language" = en ] && name+=-en
    data=$(mktemp -d -p "$work"); cp -r "$work/base/." "$data"
    env T64_SCREENSHOT_THEME=light "$@" T64_SCREENSHOT_LANGUAGE="$language" T64_SCREENSHOT_PAGE="$page" \
        XDG_CONFIG_HOME="$data/config" T64_SCREENSHOT_DATA="$data" T64_SCREENSHOT="$out/$name.png" \
        "$program" --smoke-test >/dev/null 2>&1 || echo "échec : $name" >&2
    rm -rf "$data"
}
shot() { # nom page variables…
    [[ $only == "  " || $only == *" $1 "* ]] || return 0
    one fr "$@" & one en "$@" &
    wait
}
shot analysis 2 T64_SCREENSHOT_GAME="$game" T64_SCREENSHOT_ANALYSE=1
shot humans 2 T64_SCREENSHOT_GAME="$game" T64_SCREENSHOT_ANALYSE=1 T64_SCREENSHOT_WAIT=5000 \
    T64_SCREENSHOT_DOCK='{"right": [{"panels": ["notation", "notes"], "current": 0}, {"panels": ["human", "engine", "graph"], "current": 0}]}'
shot analysis-dark 2 T64_SCREENSHOT_GAME="$game" T64_SCREENSHOT_ANALYSE=1 T64_SCREENSHOT_THEME=dark
shot croissant 2 T64_SCREENSHOT_GAME="$game" T64_SCREENSHOT_ANALYSE=1 T64_SCREENSHOT_STYLE=croissant
shot chessbase 2 T64_SCREENSHOT_GAME="$game" T64_SCREENSHOT_ANALYSE=1 T64_SCREENSHOT_STYLE=chessbase
shot library 1
shot openings 3 T64_SCREENSHOT_MOVES="e2e4 e7e5 g1f3"
shot players 6 T64_SCREENSHOT_PLAYER="Nakamura,Hi"
shot charts 1 T64_PREVIEW=libraryCharts
shot appearance 1 T64_PREVIEW=settings T64_PREVIEW_TAB=2
shot palette 1 T64_PREVIEW=commands
shot formations 4 T64_PREVIEW=formations T64_SCREENSHOT_WAIT=6000
shot statistics 7 T64_SCREENSHOT_PROFILE="Carlsen,M" T64_SCREENSHOT_CLICK=profileStatsTab T64_SCREENSHOT_WAIT=4000
shot performances 7 T64_SCREENSHOT_PROFILE="Carlsen,M" T64_SCREENSHOT_CLICK=profilePerformancesTab
# Le téléphone, au double de sa taille pour rester net.
phone="T64_MOBILE=1 QT_SCALE_FACTOR=2 T64_SCREENSHOT_WIDTH=390 T64_SCREENSHOT_HEIGHT=780"
shot phone-home 0 $phone
shot phone-play 1 $phone
shot phone-board 2 $phone T64_SCREENSHOT_GAME="$game" T64_SCREENSHOT_ANALYSE=1
shot phone-train 4 $phone
