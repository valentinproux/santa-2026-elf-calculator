"""Contrôle : rallonge exprès des programmes d'une valeur, pour voir si `echanges` retrouve la plus courte.

    PYTHONPATH=src python experiments/echanges/dmg.py | build/echanges 25 4

On retire deux valeurs intermédiaires, puis on en ajoute trois autres qui rendent tout atteignable.
"""

from __future__ import annotations

import random

from enc import set_line
from recon import relations

from elfcalc.graphe import execute
from elfcalc.verifier import load_puzzles, read_programs

WANTED = 40


def reachable(starts, values) -> set[int]:
    ways = relations(starts, values)
    known, grew = set(starts), True
    while grew:
        grew = False
        for v, rs in ways.items():
            if v not in known and any(a in known and b in known for _, a, b in rs):
                known.add(v)
                grew = True
    return known


def one_step(values, limit) -> set[int]:
    """Tout ce qui se calcule en une instruction."""
    values, out = list(values), set()
    for i, a in enumerate(values):
        for b in values[i:]:
            low, high = min(a, b), max(a, b)
            out |= {a + b, high - low, a * b, 0 if high % low else high // low}
    return {v for v in out if 0 < v <= limit}


def lengthen(puzzle, values, rng) -> list[int] | None:
    starts, limit = puzzle.starting_values, puzzle.value_limit
    inner = [v for v in values if v not in puzzle.targets]
    for _ in range(60):
        if len(inner) < 2:
            return None
        removed = rng.sample(inner, 2)
        kept = [v for v in values if v not in removed]
        if not 2 <= len(set(kept) - reachable(starts, kept)) <= 6:
            continue
        for _ in range(3):
            known = reachable(starts, kept)
            lost = [v for v in kept if v not in known]
            if not lost:
                break
            goal, direct = rng.choice(lost), one_step(known, limit)
            banned = {*kept, *starts, *removed}
            helpers = [
                w
                for x in known
                for w in (goal - x, goal + x, x - goal, goal * x, 0 if goal % x else goal // x)
                if w in direct and w not in banned
            ]
            if not helpers:
                break
            kept.append(rng.choice(helpers))
        if len(kept) == len(values) + 1 and reachable(starts, kept).issuperset(kept):
            return kept
    return None


def main() -> None:
    rng = random.Random(3)
    puzzles, programs = load_puzzles("data/puzzles.csv"), read_programs("submissions/base_123806.csv")
    ids = [i for i in puzzles if 28 <= len(programs[i]) <= 60]
    rng.shuffle(ids)
    found = 0
    for pid in ids:
        longer = lengthen(puzzles[pid], [s[0] for s in execute(puzzles[pid], programs[pid])], rng)
        if longer:
            print(set_line(puzzles[pid], longer), flush=True)
            found += 1
            if found == WANTED:
                break


if __name__ == "__main__":
    main()
