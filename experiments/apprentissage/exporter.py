"""Écrit les puzzles d'apprentissage : départs, cibles et 40 valeurs clés de la base.

    PYTHONPATH=src python experiments/apprentissage/exporter.py
"""

from __future__ import annotations

from pathlib import Path

from elfcalc.graphe import key_values
from elfcalc.verifier import load_puzzles, read_programs

WORK = Path("build/apprentissage")


def main() -> None:
    WORK.mkdir(parents=True, exist_ok=True)
    puzzles, base = load_puzzles("data/puzzles.csv"), read_programs("submissions/base_123806.csv")
    count = 0
    with open(WORK / "data.txt", "w") as f:
        for pid, program in base.items():
            p = puzzles[pid]
            if len(p.targets) < 16 or len(program) < 80:
                continue
            groups = (sorted(set(p.starting_values)), sorted(set(p.targets)), key_values(p, program)[:40])
            print(pid, p.value_limit, *(x for g in groups for x in (len(g), *g)), file=f)
            count += 1
    print(count, "puzzles")


if __name__ == "__main__":
    main()
