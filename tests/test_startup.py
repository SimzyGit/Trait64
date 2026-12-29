#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Trait64 ne doit jamais se fermer sans un mot au lancement."""
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

program = sys.argv[1]


def launch(home):
    env = dict(os.environ, HOME=str(home), XDG_DATA_HOME=str(home / "data"), XDG_CONFIG_HOME=str(home / "config"),
               XDG_CACHE_HOME=str(home / "cache"), XDG_RUNTIME_DIR=str(home), TMPDIR=str(home),
               QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software")
    return subprocess.Popen([program], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def until(condition, seconds=40):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if condition():
            return True
        time.sleep(0.1)
    return False


def text(path):
    return path.read_text(errors="replace") if path.exists() else ""


def check(condition, what):
    if not condition:
        sys.exit(f"ÉCHEC : {what}")
    print("ok -", what)


running = []
# Court : le nom d'un socket local ne dépasse pas cent signes.
with tempfile.TemporaryDirectory(prefix="t64-") as folder:
    home = Path(folder)
    data = home / "data/Trait64/Trait64"
    marker, journal = data / "demarrage.en-cours", data / "journal.txt"
    try:
        first = launch(home)
        running.append(first)
        check(until(lambda: (data / "library.sqlite").exists() and marker.exists()), "le premier lancement ouvre la bibliothèque")
        check(until(lambda: not marker.exists()) and first.poll() is None, "après quelques secondes, le lancement est tenu pour réussi")

        second = launch(home)
        running.append(second)
        check(second.wait(30) == 0 and first.poll() is None, "un second lancement rend la main à la fenêtre ouverte")

        first.kill()
        first.wait()
        marker.write_text("1")  # comme après un plantage dans les premières secondes
        third = launch(home)
        running.append(third)
        check(until(lambda: text(marker) == "2") and until(lambda: not marker.exists()) and third.poll() is None,
              "après un plantage, le logiciel repart")
        third.kill()
        third.wait()

        for suffix in ("-wal", "-shm"):
            (data / f"library.sqlite{suffix}").unlink(missing_ok=True)
        (data / "library.sqlite").write_bytes(b"ceci n'est pas une base" * 500)
        broken = launch(home)
        running.append(broken)
        check(until(lambda: "Trait64 :" in text(journal)), "une bibliothèque illisible laisse sa raison dans le journal")
        time.sleep(1)
        check(broken.poll() is None, "et la fenêtre l'explique au lieu de se fermer")
    finally:
        for process in running:
            if process.poll() is None:
                process.kill()
                process.wait()
