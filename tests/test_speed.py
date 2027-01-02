# SPDX-License-Identifier: AGPL-3.0-or-later
"""Une version ne doit pas devenir lente sans qu'on le voie.

Le banc de la base tourne sur 20 000 parties. Les temps dépendent de la machine : chacun est
donc rapporté à un calcul de référence fait au même moment, et comparé au plafond écrit
ci-dessous. Les plafonds sont larges (environ quatre fois la mesure), pour ne signaler qu'une
vraie régression : un index perdu, une boucle qui relit tout.
"""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

try:
    import resource
except ImportError:  # Windows
    resource = None

# En multiples du calcul de référence ; à relever seulement en sachant pourquoi.
CEILINGS = {
    "classify_openings": 36, "classify_openings_idle": 0.2, "deep_cursor_200": 0.2, "deep_offset_200": 0.3,
    "exact_player": 0.05, "library_page": 0.65, "opening_report": 0.05, "opening_tree": 0.05,
    "repertoire_gap": 1, "statistics": 0.05, "top_players": 0.6, "trigram_substring": 0.1, "seed": 220,
}
MEMORY_MB = 120  # le banc entier, base de 20 000 parties comprise : 38 mesurés


def reference():
    """Un travail fixe, du même ordre que ce que fait le banc : le meilleur de cinq."""
    best = None
    for _ in range(5):
        start = time.perf_counter()
        total = 0
        for i in range(400_000):
            total ^= i * 2654435761 & 0xFFFFFFFF
        best = min(best or 1e9, time.perf_counter() - start)
    return best * 1000


def main():
    unit = reference()
    with tempfile.TemporaryDirectory() as folder:
        done = subprocess.run([str(Path(sys.argv[1]).resolve()), "20000"], cwd=folder,
                              capture_output=True, text=True, timeout=280)
    if done.returncode:
        sys.exit(done.stderr)
    report = json.loads(done.stdout)
    lines, slow = ["| Mesure | ms | relatif | plafond |", "|---|---:|---:|---:|"], []
    measures = {name: value["median_ms"] for name, value in report.items()
                if isinstance(value, dict) and "median_ms" in value}
    measures["seed"] = report["seed_ms"]
    for name, value in measures.items():
        ceiling = CEILINGS.get(name)
        lines.append(f"| {name} | {value:.2f} | {value / unit:.3f} | {ceiling or '—'} |")
        if ceiling and value / unit > ceiling:
            slow.append(name)
    table = f"Référence : {unit:.1f} ms\n\n" + "\n".join(lines)
    print(table)
    if summary := os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(summary, "a", encoding="utf-8") as out:
            out.write("### Vitesse\n\n" + table + "\n")
    if resource:
        unit_kb = 1024 if sys.platform == "darwin" else 1  # macOS compte en octets
        peak = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss / unit_kb / 1024
        print(f"Mémoire au plus haut : {peak:.0f} Mo (plafond {MEMORY_MB})")
        if peak > MEMORY_MB:
            slow.append("mémoire")
    if slow:
        sys.exit("Trop lent ou trop gourmand : " + ", ".join(slow))


if __name__ == "__main__":
    main()
