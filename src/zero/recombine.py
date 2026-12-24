"""Recombine plusieurs programmes d'un même puzzle avec CP-SAT.

On réunit les valeurs de tous les programmes, on énumère toutes les recettes possibles entre
elles, et on cherche le plus petit sous-ensemble qui produit toutes les cibles. Le résultat
n'est gardé que s'il tient dans 48 registres.
"""

from __future__ import annotations

import random

from ortools.sat.python import cp_model

REGISTERS = 48


def run_values(puzzle, program):
    """Valeurs produites, dans l'ordre, avec leur recette (op, x, y) en valeurs."""
    regs = dict(enumerate(puzzle.starting_values))
    made = {}
    for op, i, j, d in program:
        x, y = regs[i], regs[j]
        v = x + y if op == "+" else x - y if op == "-" else x * y if op == "*" else x // y
        regs[d] = v
        if v not in puzzle.starting_values:
            made.setdefault(v, (op, x, y))
    return made


def all_recipes(values, starts, limit):
    """Toutes les recettes dont les opérandes et le résultat sont dans values."""
    vals = sorted(values)
    known = set(vals)
    out = {v: [] for v in vals if v not in starts}
    for a, hi in enumerate(vals):
        for lo in vals[: a + 1]:
            for op, v in (("+", hi + lo), ("-", hi - lo), ("*", hi * lo), ("/", hi // lo if hi % lo == 0 else 0)):
                if v > 0 and v <= limit and v in known and v not in starts and v != hi and v != lo:
                    out[v].append((op, hi, lo))
    return out


def allocate(puzzle, recipe, tries=60, seed=0):
    """Ordonne les recettes et attribue les registres. None si plus de 48 sont nécessaires."""
    rng = random.Random(seed)
    starts = set(puzzle.starting_values)
    users = {}
    for v, (_, x, y) in recipe.items():
        for w in {x, y}:
            users.setdefault(w, set()).add(v)
    for attempt in range(tries):
        left = {w: len(u) for w, u in users.items()}
        have = {w for w in starts if left.get(w)}
        waiting = {v: len({x, y} - starts) for v, (_, x, y) in recipe.items()}
        ready = [v for v, n in waiting.items() if n == 0]
        order, peak = [], 0
        while ready:
            # On préfère ce qui libère des registres, puis ce qui avance une valeur presque finie.
            def key(v):
                _, x, y = recipe[v]
                freed = sum(left[w] == 1 for w in {x, y})
                near = min((left[w] for w in {x, y}), default=0)
                return (bool(left.get(v)) - freed, near + (rng.random() * 3 if attempt else 0))

            v = min(ready, key=key)
            ready.remove(v)
            order.append(v)
            for w in {recipe[v][1], recipe[v][2]}:
                left[w] -= 1
                if not left[w]:
                    have.discard(w)
            have.add(v)
            peak = max(peak, len(have))
            if not left.get(v):
                have.discard(v)
            for u in users.get(v, ()):
                waiting[u] -= 1
                if not waiting[u]:
                    ready.append(u)
        if len(order) < len(recipe):
            raise ValueError("recettes cycliques")
        if peak <= REGISTERS:
            return emit(puzzle, recipe, order)
    return None


def emit(puzzle, recipe, order):
    last = {}
    for k, v in enumerate(order):
        for w in recipe[v][1:]:
            last[w] = k
    where = {}
    for r, v in enumerate(puzzle.starting_values):
        if v in last and v not in where:
            where[v] = r
    free = [r for r in range(REGISTERS - 1, -1, -1) if r not in where.values()]
    out = []
    for k, v in enumerate(order):
        op, x, y = recipe[v]
        i, j = where[x], where[y]
        for w in {x, y}:
            if last[w] == k:
                free.append(where.pop(w))
        out.append([op, i, j, free[-1]])
        if v in last:
            where[v] = free.pop()
    return out


def recombine(puzzle, programs, seconds=10.0, workers=1):
    """Renvoie (programme ou None, taille minimale trouvée, optimal prouvé)."""
    starts = set(puzzle.starting_values)
    runs = [run_values(puzzle, p) for p in programs]
    values = starts.union(*runs)
    recipes = all_recipes(values, starts, puzzle.value_limit)
    targets = [t for t in puzzle.targets if t not in starts]
    # Une valeur sans utilisateur possible et qui n'est pas une cible est inutile.
    model = cp_model.CpModel()
    used = {v: model.new_bool_var("") for v in recipes}
    rank = {v: model.new_int_var(1, 400, "") for v in recipes}
    pick = {}
    for v, options in recipes.items():
        bools = []
        for op, x, y in options:
            b = model.new_bool_var("")
            for w in {x, y} - starts:
                model.add_implication(b, used[w])
                model.add(rank[v] >= rank[w] + 1).only_enforce_if(b)
            bools.append(b)
            pick[b.index] = (v, op, x, y, b)
        model.add(sum(bools) == used[v])
    for t in targets:
        model.add(used[t] == 1)
    model.minimize(sum(used.values()))
    best = min(runs, key=len)
    level = {}
    for v, (_, x, y) in best.items():
        level[v] = 1 + max((level.get(w, 0) for w in (x, y)), default=0)
    for v in recipes:
        model.add_hint(used[v], v in best)
        model.add_hint(rank[v], level.get(v, 1))
    for v, op, x, y, b in pick.values():
        r = best.get(v)
        same = r is not None and r[0] == op and {r[1], r[2]} == {x, y}
        model.add_hint(b, same)
    solver = cp_model.CpSolver()
    solver.parameters.max_time_in_seconds = seconds
    solver.parameters.num_workers = workers
    status = solver.solve(model)
    if status not in (cp_model.OPTIMAL, cp_model.FEASIBLE):
        return None, None, False
    recipe = {v: (op, x, y) for v, op, x, y, b in pick.values() if solver.value(b)}
    return allocate(puzzle, recipe), len(recipe), status == cp_model.OPTIMAL
