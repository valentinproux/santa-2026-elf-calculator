"""Transforme un ensemble de valeurs trouvé par `echanges` en programme de 48 registres.

    PYTHONPATH=src python experiments/echanges/recon.py build/ensembles.txt submissions/base_123806.csv

Pour chaque ensemble : des recettes tirées au hasard, puis un ordre qui garde peu de valeurs vivantes.
"""

from __future__ import annotations

import collections
import random
import sys

from elfcalc.verifier import Puzzle, load_puzzles, read_programs, verify_program

REGISTERS = 48


def relations(starts, values) -> dict[int, list[tuple[str, int, int]]]:
    """Toutes les façons de faire chaque valeur à partir de deux autres."""
    ordered = sorted({*starts, *values})
    known = set(ordered)
    ways = {v: [] for v in ordered}
    for i, a in enumerate(ordered):
        for b in ordered[i:]:
            for c, op, inverse in ((a + b, "+", "-"), (a * b, "*", "/")):
                if c in known:
                    ways[c].append((op, a, b))
                    ways[a].append((inverse, c, b))
                    if a != b:
                        ways[b].append((inverse, c, a))
    ways = {v: [r for r in rs if v not in r[1:]] for v, rs in ways.items()}
    if 1 in known:
        ways[1] += [("/", a, a) for a in ordered if a != 1]
    return ways


def pick_recipes(starts, values, ways, rng) -> dict | None:
    """Une recette par valeur, dans un ordre d'apparition au hasard. None si une valeur est hors d'atteinte."""
    known, todo = set(starts), set(values)
    rank = {v: 0 for v in starts}
    chosen = {}
    while todo:
        ready = collections.defaultdict(list)
        for v in todo:
            for r in ways[v]:
                if r[1] in known and r[2] in known:
                    ready[v].append(r)
        if not ready:
            return None
        v = rng.choice(list(ready))
        # Le plus souvent, on préfère les opérandes les plus récents.
        chosen[v] = max(
            ready[v], key=lambda r: max(rank[r[1]], rank[r[2]]) * (1 if rng.random() < 0.8 else -1)
        )
        rank[v] = len(chosen)
        known.add(v)
        todo.remove(v)
    return chosen


def order_values(starts, recipe, noise, rng) -> tuple[int, list[int]]:
    """Ordonne les valeurs en gardant peu de registres occupés. Rend (pic, ordre)."""
    users = collections.defaultdict(list)
    for v, r in recipe.items():
        for w in set(r[1:]):
            users[w].append(v)
    left = {v: len(users[v]) for v in (*recipe, *starts)}
    live = {s for s in starts if left[s]}
    done, todo = set(starts), set(recipe)
    position, order, peak = {}, [], len(starts)

    def priority(v):
        operands = set(recipe[v][1:])
        freed = sum(left[w] == 1 for w in operands)
        near = min((len(set(recipe[u][1:]) - done - {v}) for u in users[v]), default=0)
        recent = max(position.get(w, 0) for w in operands)
        return bool(left[v]) - freed, near + rng.random() * noise, -recent

    while todo:
        v = min((v for v in todo if done.issuperset(recipe[v][1:])), key=priority)
        order.append(v)
        position[v] = len(order)
        todo.remove(v)
        done.add(v)
        for w in set(recipe[v][1:]):
            left[w] -= 1
            if not left[w]:
                live.discard(w)
        if left[v]:
            live.add(v)
        peak = max(peak, len(live) + (not left[v]))
    return peak, order


def emit(starts, recipe, order) -> list:
    """Attribue les registres dans l'ordre donné."""
    left = collections.Counter(w for v in order for w in set(recipe[v][1:]))
    where = {v: r for r, v in enumerate(starts) if left[v]}
    free = [r for r in range(REGISTERS) if r not in where.values()]
    program = []
    for v in order:
        op, a, b = recipe[v]
        i, j = where[a], where[b]
        for w in {a, b}:
            left[w] -= 1
            if not left[w]:
                free.append(where.pop(w))
        program.append([op, i, j, free[-1]])
        if left[v]:
            where[v] = free.pop()
    return program


def build(puzzle: Puzzle, values, tries: int, rng: random.Random) -> tuple[list | None, str]:
    starts = puzzle.starting_values
    values = set(values) - set(starts)
    ways = relations(starts, values)
    lowest = None
    for _ in range(tries):
        recipe = pick_recipes(starts, values, ways, rng)
        if recipe is None:
            return None, "valeurs hors d'atteinte"
        for k in range(6):
            peak, order = order_values(starts, recipe, 0.2 + 0.3 * k, rng)
            if peak <= REGISTERS:
                program = emit(starts, recipe, order)
                verify_program(puzzle, program)
                return program, "ok"
            lowest = min(peak, lowest or peak)
    return None, f"{lowest} registres nécessaires"


def main() -> None:
    sets, base = sys.argv[1:3]
    puzzles, programs = load_puzzles("data/puzzles.csv"), read_programs(base)
    with open(sets, encoding="utf-8") as f:
        for line in f:
            pid, before, after, *values = line.split()
            program, status = build(puzzles[pid], map(int, values), 30, random.Random(1))
            length = len(program) if program else "-"
            print(f"{pid} base {len(programs[pid])}, ensemble {before} -> {after} : {status}, {length}")


if __name__ == "__main__":
    main()
