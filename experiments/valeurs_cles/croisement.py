"""Cherche les valeurs clés sans la base, en croisant des constructions pendant trois générations.

    PYTHONPATH=src python experiments/valeurs_cles/croisement.py

Départ : les fichiers S21.out à S26.out du dossier de travail (six graines du constructeur sur K0.in).
"""

from __future__ import annotations

import json
import random
import subprocess

from instances import BASE, PUZZLES, WORK

from elfcalc.compilation import compile_cpp
from elfcalc.graphe import key_values, parse_solver_line, prune, solver_line
from zero.run import SOURCE


def main() -> None:
    random.seed(7)
    forge = compile_cpp(SOURCE, "c++20", "g++")
    ids = json.loads((WORK / "ids.json").read_text())
    population = {i: [] for i in ids}
    for seed in range(21, 27):
        for line in (WORK / f"S{seed}.out").read_text().splitlines():
            pid, program = parse_solver_line(line)
            if program:
                population[pid].append(program)

    def report(generation: int) -> None:
        gaps = [min(map(len, population[i])) - len(BASE[i]) for i in ids]
        print(f"génération {generation} : écarts {gaps}, total {sum(gaps):+d}", flush=True)

    report(0)
    for generation in range(1, 4):
        lines = []
        for pid in ids:
            pool = population[pid] = sorted(population[pid], key=len)[:6]
            for _ in range(4):
                first = key_values(PUZZLES[pid], pool[random.choice((0, 0, 1))])[:40]
                second = key_values(PUZZLES[pid], random.choice(pool))[:40]
                extra = [v for k, v in enumerate(first) if random.random() < 0.9 - 0.02 * k]
                extra += [v for v in second if random.random() < 0.25]
                lines.append(solver_line(PUZZLES[pid], dict.fromkeys([*PUZZLES[pid].targets, *extra])))
        command = [forge, "4", str(100 + generation), "2", "0.5", "0.15", "1"]
        run = subprocess.run(command, input="\n".join(lines) + "\n", capture_output=True, text=True, check=True)
        for line in run.stdout.splitlines():
            pid, program = parse_solver_line(line)
            if program:
                population[pid].append(prune(PUZZLES[pid], program))
        report(generation)


if __name__ == "__main__":
    main()
