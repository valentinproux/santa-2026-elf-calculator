"""Passage entre programmes à registres et suites de valeurs (op, a, b).

Une suite peut recalculer une valeur : elle y apparaît alors plusieurs fois.
"""

from __future__ import annotations

import csv
import sys
from collections.abc import Iterable, Sequence
from pathlib import Path

from elfcalc.verifier import Puzzle, parse_program

Step = tuple[str, int, int]


def compute(op: str, a: int, b: int) -> int:
    return a + b if op == "+" else a - b if op == "-" else a * b if op == "*" else a // b


def read_submission(path: str | Path) -> dict[str, list]:
    csv.field_size_limit(sys.maxsize)
    with open(path, newline="", encoding="utf-8") as f:
        return {row["id"]: parse_program(row["program"]) for row in csv.DictReader(f)}


def to_steps(puzzle: Puzzle, program: Sequence) -> list[Step]:
    regs = dict(enumerate(puzzle.starting_values))
    steps = []
    for op, i, j, d in program:
        a, b = regs[i], regs[j]
        steps.append((op, a, b))
        regs[d] = compute(op, a, b)
    return steps


def to_program(puzzle: Puzzle, steps: Sequence[Step]) -> list | None:
    """Alloue les registres pour cet ordre. None s'il en faut plus que le puzzle n'en a."""
    outs = [compute(*s) for s in steps]
    # Pour chaque calcul (ou valeur de départ), dernière lecture avant un recalcul éventuel.
    last: dict[tuple[int, int], int] = {}
    born = {v: -1 for v in puzzle.starting_values}
    for t, (_, a, b) in enumerate(steps):
        last[a, born[a]] = last[b, born[b]] = t
        born[outs[t]] = t
    where: dict[int, int] = {}
    free = list(range(puzzle.registers - 1, len(puzzle.starting_values) - 1, -1))
    for r, v in enumerate(puzzle.starting_values):
        if (v, -1) in last and v not in where:
            where[v] = r
        else:
            free.append(r)
    born = {v: -1 for v in puzzle.starting_values}
    program = []
    for t, (op, a, b) in enumerate(steps):
        ra, rb = where[a], where[b]
        for v in {a, b}:
            if last[v, born[v]] == t:
                free.append(where.pop(v))
        if not free:
            return None
        out, d = outs[t], free[-1]
        program.append([op, ra, rb, d])
        born[out] = t
        if (out, t) in last:
            if out in where:  # recalcul d'une valeur encore présente : l'ancienne est libérée
                free.append(where[out])
            free.remove(d)
            where[out] = d
    return program


def format_line(puzzle: Puzzle, steps: Iterable[Step]) -> str:
    steps = list(steps)
    fields = [puzzle.id, puzzle.value_limit, len(puzzle.starting_values), *puzzle.starting_values]
    fields += [len(puzzle.targets), *puzzle.targets, len(steps)]
    fields += [x for s in steps for x in s]
    return " ".join(map(str, fields))


def parse_line(line: str) -> tuple[str, int, list[Step] | None]:
    """Ligne de sortie d'ensemble.cpp : (id, pic, étapes)."""
    f = line.split()
    n = int(f[1])
    if n < 0:
        return f[0], 0, None
    return f[0], int(f[2]), [(f[k], int(f[k + 1]), int(f[k + 2])) for k in range(3, 3 + 3 * n, 3)]
