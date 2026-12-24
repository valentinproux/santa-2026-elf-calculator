"""Écrit les entrées de test5 : une cible et les valeurs disponibles sans elle.

PYTHONPATH=src python experiments/gros_hasard/jobs.py real 6 tous | build/test5 4

`real` prend les vraies cibles, `rand` des cibles au hasard de même taille, sur les mêmes valeurs.
Seuls les cônes exclusifs d'au moins `taille` valeurs sont gardés.
"""

from __future__ import annotations

import argparse
import random
from pathlib import Path

from cones import BASE, PUZZLES, RANDOM_LIST, count_uses, exclusive_cone

from elfcalc.graphe import recipes
from elfcalc.verifier import load_puzzles, read_programs


def descendants(graph: dict, value: int) -> set[int]:
    found = {value}
    for v, (_, x, y) in graph.items():
        if x in found or y in found:
            found.add(v)
    return found


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("mode", choices=("real", "rand"))
    parser.add_argument("taille", type=int)
    parser.add_argument("liste", choices=("hasard", "tous"))
    args = parser.parse_args()

    puzzles, programs = load_puzzles(PUZZLES), read_programs(BASE)
    ids = Path(RANDOM_LIST).read_text().split() if args.liste == "hasard" else list(puzzles)
    random.seed(1)
    for pid in ids:
        puzzle = puzzles[pid]
        graph = recipes(puzzle, programs[pid])
        uses = count_uses(graph)
        for t in puzzle.targets:
            if t not in graph:
                continue
            cone = exclusive_cone(puzzle.targets, graph, t)
            if len(cone) < args.taille:
                continue
            pool = {*puzzle.starting_values, *graph} - cone - descendants(graph, t)
            wanted = t
            if args.mode == "rand":
                digits = len(str(t))
                wanted = random.randrange(10 ** (digits - 1), min(10**digits, puzzle.value_limit))
            print(f"{pid}:{t}:{len(cone)}:{uses[t]}", puzzle.value_limit, wanted, len(pool), *sorted(pool))


if __name__ == "__main__":
    main()
