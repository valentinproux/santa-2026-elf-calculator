"""Score d'une soumission : python -m elfcalc.score submissions/x.csv"""

from __future__ import annotations

import argparse
import sys

from .verifier import InvalidSubmission, load_puzzles, score_submission


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("submission")
    parser.add_argument("--puzzles", default="data/puzzles.csv")
    args = parser.parse_args()
    try:
        scores = score_submission(load_puzzles(args.puzzles), args.submission)
    except InvalidSubmission as e:
        print(f"SOUMISSION INVALIDE, {e}", file=sys.stderr)
        return 1
    total = sum(scores.values())
    print(f"Soumission valide : {len(scores)} programmes")
    print(f"Score total       : {total:,}".replace(",", " "))
    print(f"Moyenne / max     : {total / len(scores):.1f} / {max(scores.values())}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
