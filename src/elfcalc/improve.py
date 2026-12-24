"""Améliore une soumission par recherche locale, puzzle par puzzle, sans jamais régresser.

    python -m elfcalc.improve --sub submissions/best.csv --rounds 10 --seconds 30

Le fichier est réécrit régulièrement (écriture atomique) : on peut arrêter et reprendre
à tout moment. Chaque programme est vérifié avant d'être gardé.
"""

from __future__ import annotations

import argparse
import os
import random
import subprocess
import time
from pathlib import Path

from .compilation import compile_tool
from .merge import read_origins, write_origins
from .verifier import (
    InvalidProgram,
    Puzzle,
    load_puzzles,
    read_programs,
    score_submission,
    verify_program,
    write_submission,
)


def encode(p: Puzzle, program: list) -> str:
    s, t = p.starting_values, p.targets
    flat = [x for instruction in program for x in instruction]
    return " ".join(map(str, (p.id, p.value_limit, len(s), *s, len(t), *t, len(program), *flat)))


def save(path: Path, programs: dict[str, list]) -> None:
    tmp = path.with_suffix(".tmp")
    write_submission(tmp, programs)
    os.replace(tmp, path)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--puzzles", default="data/puzzles.csv")
    parser.add_argument("--sub", type=Path, default=Path("submissions/best.csv"))
    parser.add_argument("--rounds", type=int, default=1)
    parser.add_argument("--seconds", type=float, default=30, help="par puzzle et par tour")
    parser.add_argument("--threads", type=int, default=max(1, (os.cpu_count() or 4) - 2))
    parser.add_argument("--width", type=int, default=4)
    parser.add_argument("--up", type=float, default=0.02, help="probabilité d'accepter +1")
    parser.add_argument("--restarts", type=int, default=2, help="constructions de zéro par tour")
    args = parser.parse_args()

    binary = compile_tool("lns")
    puzzles = load_puzzles(args.puzzles)
    score_submission(puzzles, args.sub)
    programs = read_programs(args.sub)
    origins = read_origins(args.sub)
    ours = "recherche locale elfcalc"
    for n in range(args.rounds):
        order = list(puzzles)
        random.shuffle(order)
        with subprocess.Popen(
            [str(binary), str(args.seconds), str(args.width),
             str(random.randrange(1 << 30)), str(args.threads), str(args.up), str(args.restarts)],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True,
        ) as run:
            run.stdin.write("\n".join(encode(puzzles[i], programs[i]) for i in order) + "\n")
            run.stdin.close()
            last = time.time()
            for done, line in enumerate(run.stdout, 1):
                pid, _, *rest = line.split()
                new = [[rest[k], *map(int, rest[k + 1 : k + 4])] for k in range(0, len(rest), 4)]
                if len(new) < len(programs[pid]):
                    try:
                        verify_program(puzzles[pid], new)
                        programs[pid] = new
                        old = origins.get(pid, ours)
                        origins[pid] = old if ours in old else f"{old} + {ours}"
                    except InvalidProgram as e:
                        print(f"programme refusé, {pid} : {e}", flush=True)
                if time.time() - last > 60 or done == len(order):
                    last = time.time()
                    save(args.sub, programs)
                    write_origins(args.sub, {i: origins.get(i, ours) for i in programs})
                    total = sum(map(len, programs.values()))
                    print(f"{time.strftime('%H:%M:%S')} tour {n + 1} : {done} faits, {total}", flush=True)
        if run.returncode:
            raise SystemExit(f"le solveur s'est arrêté (code {run.returncode})")


if __name__ == "__main__":
    main()
