"""Prépare les 12 puzzles du banc « valeurs clés » et les entrées du constructeur.

    PYTHONPATH=src python experiments/valeurs_cles/instances.py
    build/forge 8 21 2 0.4 0.15 1 < build/valeurs_cles/H40.in > build/valeurs_cles/H40.out

Une valeur clé est une valeur intermédiaire très réutilisée de la base ; on l'ajoute aux cibles.
Bras : K0 (rien), H10/H20/H40 (valeurs les plus réutilisées), R20/R40 (valeurs tirées au hasard).
"""

from __future__ import annotations

import json
import random
from pathlib import Path

from elfcalc.graphe import key_values, solver_line
from elfcalc.verifier import load_puzzles, read_programs

WORK = Path("build/valeurs_cles")
PUZZLES = load_puzzles("data/puzzles.csv")
BASE = read_programs("submissions/base_123806.csv")
ZERO = read_programs("submissions/zero.csv")


def main() -> None:
    WORK.mkdir(parents=True, exist_ok=True)
    ids = [i for i in BASE if 90 <= len(BASE[i]) <= 190 and len(ZERO[i]) >= 1.12 * len(BASE[i])]
    random.seed(3)
    random.shuffle(ids)
    ids = sorted(ids[:12])
    (WORK / "ids.json").write_text(json.dumps(ids))
    for arm in ("K0", "H10", "H20", "H40", "R20", "R40"):
        kind, count = arm[0], int(arm[1:])
        with open(WORK / f"{arm}.in", "w") as f:
            for pid in ids:
                keys = key_values(PUZZLES[pid], BASE[pid])
                extra = random.sample(keys, min(count, len(keys))) if kind == "R" else keys[:count]
                print(solver_line(PUZZLES[pid], [*PUZZLES[pid].targets, *extra]), file=f)
    for pid in ids:
        print(f"{pid} : base {len(BASE[pid])}, de zéro {len(ZERO[pid])}, {len(PUZZLES[pid].targets)} cibles")


if __name__ == "__main__":
    main()
