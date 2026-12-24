"""Vue d'un programme comme graphe de valeurs, pour les analyses et les expériences."""

from __future__ import annotations

import collections
from collections.abc import Iterable

from .verifier import Puzzle


def execute(puzzle: Puzzle, program: list) -> list[tuple[int, str, int, int]]:
    """Exécute un programme valide et rend (valeur, op, x, y) pour chaque instruction."""
    regs = dict(enumerate(puzzle.starting_values))
    out = []
    for op, i, j, d in program:
        x, y = regs[i], regs[j]
        v = x + y if op == "+" else x - y if op == "-" else x * y if op == "*" else x // y
        regs[d] = v
        out.append((v, op, x, y))
    return out


def recipes(puzzle: Puzzle, program: list) -> dict[int, tuple[str, int, int]]:
    """{valeur: (op, x, y)}, à sa première apparition, valeurs de départ exclues."""
    out: dict[int, tuple[str, int, int]] = {}
    for v, op, x, y in execute(puzzle, program):
        if v not in puzzle.starting_values:
            out.setdefault(v, (op, x, y))
    return out


def key_values(puzzle: Puzzle, program: list) -> list[int]:
    """Valeurs intermédiaires (ni départ ni cible), de la plus réutilisée à la moins réutilisée."""
    steps = execute(puzzle, program)
    uses = collections.Counter(w for _, _, x, y in steps for w in (x, y))
    known = {*puzzle.starting_values, *puzzle.targets}
    return sorted((v for v in dict.fromkeys(s[0] for s in steps) if v not in known), key=lambda v: -uses[v])


def prune(puzzle: Puzzle, program: list) -> list:
    """Retire les instructions qui ne servent à aucune cible."""
    writer: dict[int, int] = {}
    parents, first = [], {}
    for k, ((_, i, j, d), step) in enumerate(zip(program, execute(puzzle, program), strict=True)):
        parents.append([writer[r] for r in (i, j) if r in writer])
        first.setdefault(step[0], k)
        writer[d] = k
    todo = [first[t] for t in puzzle.targets if t in first]
    kept: set[int] = set()
    while todo:
        k = todo.pop()
        if k not in kept:
            kept.add(k)
            todo += parents[k]
    return [program[k] for k in sorted(kept)]


def solver_line(puzzle: Puzzle, targets: Iterable[int]) -> str:
    """Ligne d'entrée d'un constructeur : « id limite nS s... nT t... 0 »."""
    s, t = puzzle.starting_values, list(targets)
    return " ".join(map(str, (puzzle.id, puzzle.value_limit, len(s), *s, len(t), *t, 0)))


def parse_solver_line(line: str) -> tuple[str, list]:
    """Lit « id n op i j d op i j d ... »."""
    pid, _, *rest = line.split()
    return pid, [[rest[k], *map(int, rest[k + 1 : k + 4])] for k in range(0, len(rest) - 3, 4)]
