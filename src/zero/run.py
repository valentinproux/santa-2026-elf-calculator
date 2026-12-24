"""Construit des programmes de zéro avec forge.cpp et garde le plus court de chaque puzzle.

    PYTHONPATH=src python -m zero.run --out submissions/zero.csv --seconds 10 --pivots listes/pivots.txt

Demande un processeur AVX-512, donc pas un Mac. Le fichier de sortie est complété et
amélioré à chaque lancement ; il ne contient jamais de programme de la base publique.
"""

from __future__ import annotations

import argparse
import os
import subprocess
from pathlib import Path

from elfcalc.compilation import compile_cpp
from elfcalc.verifier import load_puzzles, read_programs, verify_program, write_submission

SOURCE = Path(__file__).with_name("forge.cpp")


def encode(puzzle) -> str:
    numbers = [puzzle.value_limit, len(puzzle.starting_values), *puzzle.starting_values]
    numbers += [len(puzzle.targets), *puzzle.targets, 0]
    return " ".join([puzzle.id, *map(str, numbers)])


def forge(puzzles, seconds=10.0, seed=1, threads=0, hot=0.4, cold=0.15, pivots=None, share=0.3):
    """Rend au fur et à mesure (id, programme vérifié)."""
    command = [compile_cpp(SOURCE, "c++20", "g++"), seconds, seed, threads or os.cpu_count(), hot, cold, 1]
    if pivots:
        command.append(pivots)
    process = subprocess.Popen(
        [str(x) for x in command], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
        text=True, env={**os.environ, "SHARE": str(share)},
    )
    by_id = {p.id: p for p in puzzles}
    process.stdin.write("".join(encode(p) + "\n" for p in puzzles))
    process.stdin.close()
    for line in process.stdout:
        pid, length, *rest = line.split()
        program = [[rest[k], *map(int, rest[k + 1 : k + 4])] for k in range(0, len(rest), 4)]
        if program or int(length) == 0 and not set(by_id[pid].targets) - set(by_id[pid].starting_values):
            verify_program(by_id[pid], program)
            yield pid, program
    if process.wait():
        raise RuntimeError(f"forge s'est arrêté avec le code {process.returncode}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", required=True)
    parser.add_argument("--puzzles", default="data/puzzles.csv")
    parser.add_argument("--pivots")
    parser.add_argument("--ids", nargs="*")
    parser.add_argument("--seconds", type=float, default=10)
    parser.add_argument("--seed", type=int, default=1)
    args = parser.parse_args()
    puzzles = load_puzzles(args.puzzles)
    best = read_programs(args.out) if Path(args.out).exists() else {}
    chosen = [puzzles[i] for i in args.ids] if args.ids else list(puzzles.values())
    for pid, program in forge(chosen, args.seconds, args.seed, pivots=args.pivots):
        if pid not in best or len(program) < len(best[pid]):
            best[pid] = program
            write_submission(args.out, best)
    print(f"{len(best)} puzzles, {sum(map(len, best.values()))} instructions")


if __name__ == "__main__":
    main()
