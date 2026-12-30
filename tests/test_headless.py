#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Les commandes sans fenêtre : importer, exporter, analyser."""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

program = sys.argv[1]
PGN = '[White "A"]\n[Black "B"]\n[Result "1-0"]\n\n1. e4 e5 2. Nf3 1-0\n\n[White "C"]\n[Black "D"]\n[Result "*"]\n\n1. d4 *\n'


def check(condition, what):
    if not condition:
        sys.exit(f"ÉCHEC : {what}")
    print("ok -", what)


with tempfile.TemporaryDirectory(prefix="t64-") as folder:
    home = Path(folder)
    # Ni écran ni greffon d'affichage : un serveur n'en a pas.
    env = dict(os.environ, HOME=folder, XDG_DATA_HOME=folder, XDG_CONFIG_HOME=folder, QT_QPA_PLATFORM="aucune")
    env.pop("DISPLAY", None)

    def run(*arguments):
        done = subprocess.run([program, *map(str, arguments)], env=env, capture_output=True, text=True, timeout=60)
        return done.returncode, done.stdout + done.stderr

    source, out = home / "parties.pgn", home / "sortie.pgn"
    source.write_text(PGN)
    code, text = run("importer", source)
    check(code == 0 and "2" in text, "deux parties importées")
    code, _ = run("import", source)
    code, _ = run("export", "-o", out)
    check(code == 0 and out.read_text().count("[White ") == 2, "la bibliothèque s'exporte, sans doublon")
    out.write_text("à garder")
    code, _ = run("export", "-o", out, "--base", home / "absente.sqlite")
    check(code == 1 and out.read_text() == "à garder", "un échec laisse l'ancien fichier")
    check(run("import")[0] == 1, "sans fichier, la commande échoue")
    code, text = run("--help")
    check(code == 0 and "analyse" in text, "l'aide s'affiche sans ouvrir de fenêtre")
    check(run("--version")[0] == 0, "la version aussi")
    engine = os.environ.get("T64_STOCKFISH") or shutil.which("stockfish")
    if engine:
        code, text = run("analyse", source, "-o", out, "--engine", engine, "--time", 50)
        check(code == 0 and out.read_text().count("[%eval") == 6, f"chaque position est évaluée {text}")
