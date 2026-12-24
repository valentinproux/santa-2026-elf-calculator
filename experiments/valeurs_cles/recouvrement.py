"""Combien des 40 valeurs clés de la base se retrouvent dans des constructions indépendantes ?

    PYTHONPATH=src python experiments/valeurs_cles/recouvrement.py build/valeurs_cles/S2?.out

Chaque fichier est une sortie du constructeur sur K0.in, avec sa propre graine.
"""

from __future__ import annotations

import collections
import json
import sys
from pathlib import Path

from instances import BASE, PUZZLES, WORK

from elfcalc.graphe import execute, key_values, parse_solver_line


def main() -> None:
    runs = [dict(map(parse_solver_line, Path(f).read_text().splitlines())) for f in sys.argv[1:]]
    for pid in json.loads((WORK / "ids.json").read_text()):
        keys = key_values(PUZZLES[pid], BASE[pid])[:40]
        seen = collections.Counter()
        for run in runs:
            seen.update({step[0] for step in execute(PUZZLES[pid], run[pid])})
        gaps = [len(run[pid]) - len(BASE[pid]) for run in runs]
        once, often = sum(seen[k] > 0 for k in keys), sum(seen[k] > 2 for k in keys)
        print(f"{pid} écarts {gaps}, clés vues au moins une fois {once}/{len(keys)}, trois fois {often}")


if __name__ == "__main__":
    main()
