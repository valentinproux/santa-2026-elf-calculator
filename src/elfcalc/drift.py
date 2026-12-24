"""Fait dériver les programmes les plus courts, tour après tour, pour en trouver de meilleurs.

    python -m elfcalc.drift --list build/reste.txt --hours 5

Chaque tour lance un cycle de recuit (walk.cpp) par puzzle. Un programme aussi court mais
différent remplace le point de départ du tour suivant (`--state`), ce qui éloigne peu à peu
de l'original. Un programme plus court va dans `--sub`, avec son origine. Tout est vérifié
et réécrit après chaque lot : on peut arrêter et reprendre à tout moment.
"""

from __future__ import annotations

import argparse
import os
import random
import time
from pathlib import Path

from .compilation import compile_tool
from .improve import save
from .merge import read_origins, write_origins
from .race import call
from .verifier import load_puzzles, read_programs, score_submission

OURS = "recuit elfcalc"


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--puzzles", default="data/puzzles.csv")
    parser.add_argument("--sub", type=Path, default=Path("submissions/best.csv"))
    parser.add_argument("--state", type=Path, default=Path("submissions/derive.csv"))
    parser.add_argument("--list", type=Path, help="fichier d'identifiants (tous par défaut)")
    parser.add_argument("--seconds", type=float, default=45, help="par puzzle et par tour")
    parser.add_argument("--hot", type=float, nargs="+", default=[0.3, 0.4, 0.5])
    parser.add_argument("--cold", type=float, default=0.13)
    parser.add_argument("--threads", type=int, default=max(1, (os.cpu_count() or 4) - 1))
    parser.add_argument("--batch", type=int, default=45)
    parser.add_argument("--hours", type=float, default=1)
    args = parser.parse_args()

    walk = compile_tool("walk")
    puzzles = load_puzzles(args.puzzles)
    score_submission(puzzles, args.sub)
    best = read_programs(args.sub)
    origins = read_origins(args.sub)
    state = read_programs(args.state) if args.state.exists() else {}
    # Le point de départ n'est repris que s'il est aussi court que la soumission.
    state = {i: state[i] if i in state and len(state[i]) <= len(p) else p for i, p in best.items()}
    ids = args.list.read_text().split() if args.list else list(puzzles)
    begin, turn = time.time(), 0
    while True:
        turn += 1
        random.shuffle(ids)
        gain = moved = 0
        for k in range(0, len(ids), args.batch):
            if time.time() - begin > args.hours * 3600:
                return
            hot, seed = random.choice(args.hot), random.randrange(1 << 30)
            command = [walk, args.seconds, seed, args.threads, hot, args.cold, args.seconds]
            starts = [(i, state[i]) for i in ids[k : k + args.batch]]
            for pid, program in call(command, starts, puzzles):
                if len(program) > len(state[pid]):
                    continue
                moved += program != state[pid]
                state[pid] = program
                if len(program) < len(best[pid]):
                    print(f"{pid} {len(best[pid])} -> {len(program)}", flush=True)
                    gain += len(best[pid]) - len(program)
                    best[pid] = program
                    old = origins.get(pid, OURS)
                    origins[pid] = old if OURS in old else f"{old} + {OURS}"
            save(args.state, state)
            save(args.sub, best)
            write_origins(args.sub, {i: origins.get(i, OURS) for i in best})
            total = sum(map(len, best.values()))
            done = min(k + args.batch, len(ids))
            print(f"{time.strftime('%H:%M:%S')} tour {turn} : {done} faits, "
                  f"{moved} déplacés, gain {gain}, total {total}", flush=True)


if __name__ == "__main__":
    main()
