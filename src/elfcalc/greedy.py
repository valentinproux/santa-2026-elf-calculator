"""Lance le solveur glouton, vérifie chaque programme et écrit une soumission.

    python -m elfcalc.greedy --seconds 0 --out submissions/greedy.csv

`--start` reprend une soumission existante : on garde le plus court des deux programmes.
"""

from __future__ import annotations

import argparse
import csv
import os
import subprocess

from .compilation import compile_tool
from .verifier import (
    InvalidProgram,
    Puzzle,
    load_puzzles,
    parse_program,
    score_submission,
    verify_program,
    write_submission,
)


def solve(
    puzzles: dict[str, Puzzle], seconds: float, width: int = 20, seed: int = 1, threads: int = 0
) -> dict[str, list]:
    """Renvoie les programmes valides ; les échecs sont affichés et omis."""
    threads = threads or max(1, (os.cpu_count() or 4) - 2)
    lines = []
    for p in puzzles.values():
        s, t = p.starting_values, p.targets
        lines.append(" ".join(map(str, (p.id, p.value_limit, len(s), *s, len(t), *t))))
    run = subprocess.run(
        [str(compile_tool("greedy")), str(seconds), str(width), str(seed), str(threads)],
        input="\n".join(lines) + "\n",
        stdout=subprocess.PIPE,
        text=True,
        check=True,
    )
    programs: dict[str, list] = {}
    for line in run.stdout.splitlines():
        pid, _, *rest = line.split()
        programs[pid] = [
            [rest[k], *map(int, rest[k + 1 : k + 4])] for k in range(0, len(rest), 4)
        ]
    valid = {}
    for pid, p in puzzles.items():
        try:
            verify_program(p, programs.get(pid, []))
            valid[pid] = programs.get(pid, [])
        except InvalidProgram as e:
            print(f"échec du solveur, {pid} : {e}")
    return valid


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--puzzles", default="data/puzzles.csv")
    parser.add_argument("--out", default="submissions/greedy.csv")
    parser.add_argument("--start", help="soumission à améliorer")
    parser.add_argument("--seconds", type=float, default=0.0, help="temps par puzzle (au moins un essai)")
    parser.add_argument("--threads", type=int, default=0, help="0 = tous les cœurs sauf deux")
    parser.add_argument("--width", type=int, default=20)
    parser.add_argument("--seed", type=int, default=1)
    args = parser.parse_args()

    puzzles = load_puzzles(args.puzzles)
    programs = solve(puzzles, args.seconds, args.width, args.seed, args.threads)
    if args.start:
        score_submission(puzzles, args.start)  # lève une erreur si elle est invalide
        with open(args.start, newline="", encoding="utf-8") as f:
            for row in csv.DictReader(f):
                old = parse_program(row["program"])
                if row["id"] not in programs or len(old) < len(programs[row["id"]]):
                    programs[row["id"]] = old
    write_submission(args.out, programs)
    total = sum(score_submission(puzzles, args.out).values())
    print(f"{args.out} : {total:,} instructions".replace(",", " "))


if __name__ == "__main__":
    main()
