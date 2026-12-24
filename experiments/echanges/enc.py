"""Écrit les entrées de `echanges` : un puzzle et l'ensemble des valeurs de son programme.

PYTHONPATH=src python experiments/echanges/enc.py submissions/base_123806.csv listes/flous_401.txt \
    | build/echanges 25 4 > build/ensembles.txt 2> build/journal.txt

`all` à la place de la liste prend tous les puzzles ; `--sauf LISTE` en retire.
"""

from __future__ import annotations

import argparse
from pathlib import Path

from elfcalc.graphe import execute
from elfcalc.verifier import Puzzle, load_puzzles, read_programs


def set_line(puzzle: Puzzle, values) -> str:
    s, t, v = puzzle.starting_values, puzzle.targets, list(values)
    return " ".join(map(str, (puzzle.id, puzzle.value_limit, len(s), *s, len(t), *t, len(v), *v)))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("base")
    parser.add_argument("liste")
    parser.add_argument("--sauf", type=Path)
    parser.add_argument("--puzzles", default="data/puzzles.csv")
    args = parser.parse_args()
    puzzles, programs = load_puzzles(args.puzzles), read_programs(args.base)
    ids = list(puzzles) if args.liste == "all" else Path(args.liste).read_text().split()
    skip = set(args.sauf.read_text().split()) if args.sauf else set()
    for pid in ids:
        if pid not in skip:
            values = dict.fromkeys(step[0] for step in execute(puzzles[pid], programs[pid]))
            print(set_line(puzzles[pid], values))


if __name__ == "__main__":
    main()
