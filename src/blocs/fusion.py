"""Garde, pour chaque puzzle, le plus court programme valide entre la base et les sorties de `blocs`.

Usage, depuis la racine du projet :
    PYTHONPATH=src python src/blocs/fusion.py --base submissions/base_123806.csv \
        --out submissions/fusion.csv sortie1.csv sortie2.csv
"""

from __future__ import annotations

import argparse
import sys

from elfcalc.verifier import (
    InvalidProgram,
    load_puzzles,
    read_programs,
    score_submission,
    verify_program,
    write_submission,
)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("candidates", nargs="+")
    parser.add_argument("--base", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--puzzles", default="data/puzzles.csv")
    args = parser.parse_args()

    puzzles = load_puzzles(args.puzzles)
    base_scores = score_submission(puzzles, args.base)
    best = read_programs(args.base)
    for path in args.candidates:
        for pid, program in read_programs(path).items():
            if len(program) >= len(best[pid]):
                continue
            try:
                verify_program(puzzles[pid], program)
            except InvalidProgram as e:
                print(f"{path} {pid} ignoré : {e}", file=sys.stderr)
                continue
            best[pid] = program
    write_submission(args.out, best)

    scores = score_submission(puzzles, args.out)
    shorter = {pid: base_scores[pid] - n for pid, n in scores.items() if n < base_scores[pid]}
    for pid, gain in sorted(shorter.items()):
        print(f"{pid} : {base_scores[pid]} -> {scores[pid]} (-{gain})")
    print(f"Base {sum(base_scores.values())}, résultat {sum(scores.values())}, {len(shorter)} puzzles raccourcis")


if __name__ == "__main__":
    main()
