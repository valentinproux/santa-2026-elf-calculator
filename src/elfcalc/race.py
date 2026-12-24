"""Construit des programmes de zéro par une course à élimination, puzzle par puzzle.

    python -m elfcalc.race --ids scored_0018 scored_0213
    python -m elfcalc.race --list build/ordre.txt --hours 7

Pour chaque puzzle : beaucoup de constructions différentes autour des pivots détectés
(lns.cpp), un recuit court pour toutes (walk.cpp), puis de plus en plus long pour les
meilleures seulement. Le départ compte plus que la durée du recuit : mieux vaut en
essayer beaucoup. Nos programmes vont dans `--out`, à fusionner ensuite avec `merge`.
Le fichier est réécrit après chaque lot : on peut arrêter et reprendre à tout moment.
"""

from __future__ import annotations

import argparse
import os
import random
import subprocess
import time
from collections import defaultdict
from pathlib import Path

from .compilation import compile_tool
from .improve import encode, save
from .verifier import InvalidProgram, Puzzle, load_puzzles, read_programs, verify_program

# (programmes gardés, secondes chacun, température de départ, température finale)
STAGES = ((24, 6, 0.5, 0.2), (6, 20, 0.35, 0.14), (2, 90, 0.35, 0.12))

Entry = tuple[str, list]


def call(command: list, entries: list[Entry], puzzles: dict[str, Puzzle], **env: str) -> list[Entry]:
    """Lance un outil sur des couples (puzzle, programme) et rend les programmes valides."""
    lines = []
    for k, (pid, program) in enumerate(entries):
        name, rest = encode(puzzles[pid], program).split(" ", 1)
        lines.append(f"{name}#{k} {rest}")
    run = subprocess.run(
        [str(x) for x in command], input="\n".join(lines) + "\n", text=True, check=True,
        stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, env={**os.environ, **env},
    )
    out = []
    for line in run.stdout.splitlines():
        name, _, *rest = line.split()
        pid = name.split("#")[0]
        program = [[rest[k], *map(int, rest[k + 1 : k + 4])] for k in range(0, len(rest), 4)]
        try:
            verify_program(puzzles[pid], program)
        except InvalidProgram:
            continue  # construction inachevée dans le temps imparti
        out.append((pid, program))
    return out


def shortest(entries: list[Entry], count: int) -> list[Entry]:
    groups = defaultdict(list)
    for pid, program in entries:
        groups[pid].append(program)
    return [(pid, p) for pid, group in groups.items() for p in sorted(group, key=len)[:count]]


def race(ids: list[str], puzzles: dict[str, Puzzle], pivots: str, threads: int,
         build: float = 1) -> dict[str, list]:
    lns, walk = compile_tool("lns"), compile_tool("walk")
    starts = [(pid, []) for pid in ids for _ in range(STAGES[0][0])]
    # CL=-1 : construire seulement, sans recherche locale.
    entries = call(
        [lns, build, 4, random.randrange(1 << 30), threads, 0, 1000], starts, puzzles,
        PIVOTS=pivots, CL="-1",
    )
    for keep, seconds, hot, cold in STAGES:
        entries = shortest(entries, keep)
        random.shuffle(entries)
        if entries:
            seed = random.randrange(1 << 30)
            entries = call([walk, seconds, seed, threads, hot, cold, seconds], entries, puzzles)
    return dict(shortest(entries, 1))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--puzzles", default="data/puzzles.csv")
    parser.add_argument("--pivots", default="listes/pivots.txt")
    parser.add_argument("--reference", default="submissions/best.csv", help="pour l'affichage")
    parser.add_argument("--out", type=Path, default=Path("submissions/pivots.csv"))
    parser.add_argument("--ids", nargs="*", default=[])
    parser.add_argument("--list", type=Path, help="fichier d'identifiants, dans l'ordre à traiter")
    parser.add_argument("--batch", type=int, default=9)
    parser.add_argument("--threads", type=int, default=max(1, (os.cpu_count() or 4) - 1))
    parser.add_argument("--build", type=float, default=1, help="secondes par construction")
    parser.add_argument("--again", action="store_true", help="refaire aussi les puzzles déjà faits")
    parser.add_argument("--hours", type=float, default=1e9)
    args = parser.parse_args()

    puzzles = load_puzzles(args.puzzles)
    reference = read_programs(args.reference)
    # Une soumission doit contenir tous les puzzles : ceux qui manquent viennent de la référence
    # au moment de la fusion ; ici on ne garde que les nôtres.
    ours = read_programs(args.out) if args.out.exists() else {}
    ids = args.ids + (args.list.read_text().split() if args.list else [])
    if not args.again:
        ids = [i for i in ids if i not in ours]
    begin = time.time()
    for k in range(0, len(ids), args.batch):
        if time.time() - begin > args.hours * 3600:
            break
        found = race(ids[k : k + args.batch], puzzles, args.pivots, args.threads, args.build)
        for pid, program in found.items():
            old, base = ours.get(pid), len(reference[pid])
            if old is None or len(program) < len(old):
                ours[pid] = program
            print(f"{pid} course {len(program)} référence {base} ({len(program) - base:+d})", flush=True)
        save(args.out, ours)
        gain = sum(max(0, len(reference[i]) - len(p)) for i, p in ours.items())
        print(f"{time.strftime('%H:%M:%S')} {len(ours)} puzzles faits, gain {gain}", flush=True)


if __name__ == "__main__":
    main()
