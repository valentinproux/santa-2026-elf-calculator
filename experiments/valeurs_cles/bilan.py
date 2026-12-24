"""Écart à la base des sorties du constructeur, après retrait des instructions inutiles.

    PYTHONPATH=src python experiments/valeurs_cles/bilan.py build/valeurs_cles/ids.json K0.out H40.out

Des fichiers séparés par des virgules comptent comme plusieurs essais du même bras. Les cibles sont
vérifiées : le constructeur peut rendre un programme incomplet, qui paraîtrait plus court.
"""

from __future__ import annotations

import json
import sys
from pathlib import Path

from elfcalc.graphe import parse_solver_line, prune
from elfcalc.verifier import InvalidProgram, load_puzzles, read_programs, verify_program


def main() -> None:
    puzzles, base = load_puzzles("data/puzzles.csv"), read_programs("submissions/base_123806.csv")
    ids = json.loads(Path(sys.argv[1]).read_text())
    for arm in sys.argv[2:]:
        gaps, invalid = {}, 0
        for file in arm.split(","):
            for line in Path(file).read_text().splitlines():
                pid, program = parse_solver_line(line)
                try:
                    verify_program(puzzles[pid], program)
                except InvalidProgram:
                    invalid += 1
                    continue
                gap = len(prune(puzzles[pid], program)) - len(base[pid])
                gaps[pid] = min(gap, gaps.get(pid, gap))
        print(f"{arm} : écarts {[gaps.get(i) for i in ids]}, total {sum(gaps.values()):+d}, "
              f"{len(ids) - len(gaps)} sans programme, {invalid} sorties invalides")


if __name__ == "__main__":
    main()
