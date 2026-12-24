"""Donne les valeurs clés prédites au constructeur, sur 24 puzzles jamais vus par le modèle.

    PYTHONPATH=src python experiments/apprentissage/injecter.py
    build/forge 8 1 4 0.4 0.15 1 < build/apprentissage/M10.in > build/apprentissage/M10.out
    PYTHONPATH=src python experiments/valeurs_cles/bilan.py build/apprentissage/ids.json \\
        build/apprentissage/M10.out

Bras : K0 (rien), M10/M20 (10 ou 20 premières), O (toutes les vraies clés de la liste, soit un
classement parfait), KS et MS (six essais courts, sans clé ou avec un tirage parmi les 40 premières).
"""

from __future__ import annotations

import json
import random

import lightgbm as lgb
import numpy as np
from donnees import TEST, features, load, puzzle_rows
from exporter import WORK

from elfcalc.graphe import key_values, solver_line
from elfcalc.verifier import load_puzzles, read_programs


def value(row: np.ndarray) -> int:
    """Le flottant 32 bits perd la valeur : on la retrouve par son log2 et ses 24 bits bas."""
    low, approx = int(row[19]), 2.0 ** float(row[4])
    k = round((approx - low) / 2**24)
    return min((v for d in (-1, 0, 1) if (v := (k + d) * 2**24 + low) > 0), key=lambda v: abs(v - approx))


def main() -> None:
    puzzles, base = load_puzzles("data/puzzles.csv"), read_programs("submissions/base_123806.csv")
    names, test = [row[0] for row in puzzle_rows()], load(TEST)
    score = lgb.Booster(model_file=WORK / "modele.txt").predict(features(test))
    random.seed(1)
    chosen = [k for k in np.unique(test[:, 0]).astype(int) if 90 <= len(base[names[k]]) <= 190]
    random.shuffle(chosen)
    chosen = sorted(chosen[:24])
    (WORK / "ids.json").write_text(json.dumps([names[k] for k in chosen]))
    arms = {name: [] for name in ("K0", "M10", "M20", "O", "MS", "KS")}
    hits = []
    for k in chosen:
        puzzle = puzzles[names[k]]
        keys = key_values(puzzle, base[puzzle.id])[:40]
        rows = np.where(test[:, 0] == k)[0]
        rows = rows[np.argsort(-score[rows])]
        top = [value(test[r]) for r in rows[:60]]
        listed = {value(test[r]) for r in rows if test[r, 1]}
        hits.append([sum(v in keys for v in top[:n]) for n in (10, 20, 40)])

        def add(arm: str, extra, puzzle=puzzle) -> None:
            arms[arm].append(solver_line(puzzle, dict.fromkeys([*puzzle.targets, *extra])))

        add("K0", [])
        add("M10", top[:10])
        add("M20", top[:20])
        add("O", [v for v in keys if v in listed])
        for _ in range(6):
            add("KS", [])
            add("MS", [v for r, v in enumerate(top[:40]) if random.random() < 0.45 * 0.97**r][:12])
    print("clés justes en moyenne (top 10, 20, 40) :", np.mean(hits, 0).round(1).tolist())
    for arm, lines in arms.items():
        (WORK / f"{arm}.in").write_text("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
