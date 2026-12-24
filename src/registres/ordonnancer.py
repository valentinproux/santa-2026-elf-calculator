"""Ordonnancement exact (CP-SAT) d'un ensemble de valeurs dans un nombre limité de registres.

Chaque valeur occupe un registre de son calcul à sa dernière lecture. Le modèle choisit
l'ordre, une recette par valeur parmi toutes celles que l'ensemble permet, et peut calculer
une valeur une deuxième fois pour ne pas la garder (idée de Checkmate, arXiv 1910.02653).
Le coût est le nombre total de calculs.
"""

from __future__ import annotations

from dataclasses import dataclass
from math import isqrt

from ortools.sat.python import cp_model

from elfcalc.verifier import Puzzle

from .programmes import Step, compute


@dataclass
class Result:
    status: str  # OPTIMAL, FEASIBLE, INFEASIBLE ou UNKNOWN
    steps: list[Step] | None


def recipes(value: int, values: set[int], limit: int) -> list[Step]:
    """Toutes les façons d'obtenir `value` avec deux valeurs de l'ensemble (sans elle-même)."""
    found = []
    for w in values:
        if w == value:
            continue
        if w < value - w and value - w in values:
            found.append(("+", value - w, w))
        if value + w <= limit and value + w in values:
            found.append(("-", value + w, w))
        if 1 < w <= value // w and value % w == 0 and value // w in values:
            found.append(("*", value // w, w))
        if w > 1 and value * w <= limit and value * w in values:
            found.append(("/", value * w, w))
    if value % 2 == 0 and value // 2 in values:
        found.append(("+", value // 2, value // 2))
    root = isqrt(value)
    if root > 1 and root * root == value and root in values and ("*", root, root) not in found:
        found.append(("*", root, root))
    return found


def schedule(
    puzzle: Puzzle,
    steps: list[Step],
    budget: int,
    seconds: float = 60,
    workers: int = 4,
    copies: int = 2,
    all_recipes: bool = True,
    registers: int | None = None,
) -> Result:
    """Cherche au plus `budget` calculs tenant dans les registres, en partant de `steps`."""
    starts = set(puzzle.starting_values)
    targets = set(puzzle.targets) - starts
    registers = registers or puzzle.registers
    order: dict[int, int] = {}
    first: dict[int, Step] = {}
    for step in steps:
        value = compute(*step)
        if value not in starts and value not in first:
            order[value] = len(order)
            first[value] = step
    values = starts | set(first)
    horizon = budget
    m = cp_model.CpModel()

    # Une « copie » est un calcul éventuel d'une valeur : (présente, début, fin).
    copy: dict[tuple[int, int], tuple] = {}
    intervals, positions = [], []
    for v in values:
        if v in starts:
            end = m.new_int_var(0, horizon, "")
            copy[v, 0] = (1, -1, end)
            intervals.append(m.new_interval_var(0, end, end, ""))
            continue
        for c in range(copies):
            here = m.new_bool_var("")
            begin = m.new_int_var(0, horizon - 1, "")
            size = m.new_int_var(1, horizon, "")
            end = m.new_int_var(1, horizon, "")
            copy[v, c] = (here, begin, end)
            intervals.append(m.new_optional_interval_var(begin, size, end, here, ""))
            positions.append(m.new_optional_fixed_size_interval_var(begin, 1, here, ""))
            if c == 0 and v in targets:
                m.add(here == 1)
            if c == 0:
                m.add_hint(begin, min(order[v], horizon - 1))
                m.add_hint(here, 1)
            else:
                m.add_hint(here, 0)
                before = copy[v, c - 1]
                m.add_implication(here, before[0])
                m.add(before[2] <= begin).only_enforce_if(here)

    chosen = []
    for v in first:
        options = recipes(v, values, puzzle.value_limit) if all_recipes else [first[v]]
        for c in range(copies):
            here, begin, _ = copy[v, c]
            picks = []
            for option in options:
                pick = m.new_bool_var("")
                if c == 0:
                    same = option[0] == first[v][0] and {*option[1:]} == {*first[v][1:]}
                    m.add_hint(pick, int(same))
                picks.append(pick)
                chosen.append((v, c, option, pick))
                for x in {option[1], option[2]}:
                    sources = []
                    for d in range(1 if x in starts else copies):
                        there, made, end = copy[x, d]
                        use = pick if x in starts or copies == 1 else m.new_bool_var("")
                        if x not in starts:
                            m.add_implication(use, there)
                            m.add(made < begin).only_enforce_if(use)
                        m.add(end >= begin).only_enforce_if(use)
                        sources.append(use)
                    if len(sources) > 1:
                        m.add_bool_or(sources).only_enforce_if(pick)
            m.add(sum(picks) == here)

    m.add_no_overlap(positions)
    m.add_cumulative(intervals, [1] * len(intervals), registers)
    total = sum(copy[key][0] for key in copy if key[0] not in starts)
    m.add(total <= budget)

    solver = cp_model.CpSolver()
    solver.parameters.max_time_in_seconds = seconds
    solver.parameters.num_workers = workers
    status = solver.solve(m)
    name = solver.status_name(status)
    if status not in (cp_model.OPTIMAL, cp_model.FEASIBLE):
        return Result(name, None)
    done = [(solver.value(copy[v, c][1]), option) for v, c, option, pick in chosen if solver.value(pick)]
    return Result(name, [option for _, option in sorted(done, key=lambda x: x[0])])
