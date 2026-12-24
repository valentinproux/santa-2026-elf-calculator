"""Fusionne des soumissions : le plus court programme valide de chaque puzzle.

    python -m elfcalc.merge --out submissions/best.csv \\
        nous=submissions/best.csv "auteur (lien)=submissions/public/x.csv"

L'origine de chaque programme est notée dans <out>.origins.csv, pour citer les auteurs.
À longueur égale, la première source citée l'emporte. Un programme invalide est ignoré.
Si une source a déjà son fichier d'origines, celles-ci sont reprises.
"""

from __future__ import annotations

import argparse
import collections
import csv
import sys
from pathlib import Path

from .verifier import (
    InvalidProgram,
    Puzzle,
    load_puzzles,
    parse_program,
    score_submission,
    verify_program,
    write_submission,
)


def origins_path(submission: str | Path) -> Path:
    return Path(f"{submission}.origins.csv")


def read_origins(submission: str | Path) -> dict[str, str]:
    path = origins_path(submission)
    if not path.exists():
        return {}
    with open(path, newline="", encoding="utf-8") as f:
        return {row["id"]: row["origin"] for row in csv.DictReader(f)}


def write_origins(submission: str | Path, origins: dict[str, str]) -> None:
    with open(origins_path(submission), "w", newline="", encoding="utf-8") as f:
        writer = csv.writer(f, lineterminator="\n")
        writer.writerow(["id", "origin"])
        writer.writerows(origins.items())


def merge(
    puzzles: dict[str, Puzzle], sources: list[tuple[str, str]]
) -> tuple[dict[str, list], dict[str, str]]:
    csv.field_size_limit(sys.maxsize)
    best: dict[str, list] = {}
    origins: dict[str, str] = {}
    for label, path in sources:
        known = read_origins(path)
        invalid = 0
        with open(path, newline="", encoding="utf-8") as f:
            for row in csv.DictReader(f):
                pid = row["id"]
                if pid not in puzzles:
                    continue
                try:
                    program = parse_program(row["program"])
                    verify_program(puzzles[pid], program)
                except InvalidProgram:
                    invalid += 1
                    continue
                if pid not in best or len(program) < len(best[pid]):
                    best[pid], origins[pid] = program, known.get(pid, label)
        if invalid:
            print(f"{label} : {invalid} programme(s) invalide(s) ignoré(s)")
    return {i: best[i] for i in puzzles if i in best}, {i: origins[i] for i in puzzles if i in best}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sources", nargs="+", help="origine=fichier.csv")
    parser.add_argument("--out", required=True)
    parser.add_argument("--puzzles", default="data/puzzles.csv")
    args = parser.parse_args()
    puzzles = load_puzzles(args.puzzles)
    programs, origins = merge(puzzles, [tuple(s.rsplit("=", 1)) for s in args.sources])
    write_submission(args.out, programs)
    write_origins(args.out, origins)
    total = sum(score_submission(puzzles, args.out).values())
    print(f"{args.out} : {total} instructions")
    for origin, n in collections.Counter(origins.values()).most_common():
        print(f"  {n:4d}  {origin}")


if __name__ == "__main__":
    main()
