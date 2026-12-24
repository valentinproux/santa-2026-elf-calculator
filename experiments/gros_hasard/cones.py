"""Taille du cône exclusif de chaque cible : ce qu'on économiserait en la retirant.

PYTHONPATH=src python experiments/gros_hasard/cones.py
"""

from __future__ import annotations

import collections
from pathlib import Path

from elfcalc.graphe import recipes
from elfcalc.verifier import load_puzzles, read_programs

PUZZLES = "data/puzzles.csv"
BASE = "submissions/base_123806.csv"
RANDOM_LIST = "listes/hasard_134.txt"


def count_uses(graph: dict) -> collections.Counter:
    return collections.Counter(w for _, x, y in graph.values() for w in {x, y})


def exclusive_cone(targets, graph: dict, target: int) -> set[int]:
    """`target` et les valeurs hors cibles qui ne servent qu'à elle."""
    uses, targets = count_uses(graph), set(targets)
    cone, todo = set(), [target]
    while todo:
        v = todo.pop()
        cone.add(v)
        for w in set(graph[v][1:]):
            uses[w] -= 1
            if uses[w] == 0 and w in graph and w not in targets:
                todo.append(w)
    return cone


def main() -> None:
    puzzles, programs = load_puzzles(PUZZLES), read_programs(BASE)
    for name, ids in (("hasard", Path(RANDOM_LIST).read_text().split()), ("tous", list(puzzles))):
        sizes, leaves = collections.Counter(), collections.Counter()
        for pid in ids:
            puzzle = puzzles[pid]
            graph = recipes(puzzle, programs[pid])
            uses = count_uses(graph)
            for t in puzzle.targets:
                if t in graph:
                    size = len(exclusive_cone(puzzle.targets, graph, t))
                    sizes[size] += 1
                    leaves[size] += uses[t] == 0
        length = sum(len(programs[pid]) for pid in ids)
        print(f"{name} : {len(ids)} puzzles, {length} instructions")
        print("  cônes (taille, nombre)     ", sorted(sizes.items()))
        print("  dont cibles jamais relues  ", sorted((+leaves).items()))


if __name__ == "__main__":
    main()
