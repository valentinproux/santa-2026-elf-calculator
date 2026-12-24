"""Entraîne un modèle LightGBM à classer les valeurs clés, et le compare à des classements simples.

    PYTHONPATH=src python experiments/apprentissage/entrainer.py
"""

from __future__ import annotations

import lightgbm as lgb
import numpy as np
from donnees import TEST, TRAIN, features, load, puzzle_rows
from exporter import WORK

TOPS = (20, 40, 100, 300, 1000, 3000)
PARAMETERS = {
    "objective": "binary",
    "learning_rate": 0.05,
    "num_leaves": 31,
    "min_data_in_leaf": 50,
    "feature_fraction": 0.8,
    "num_threads": 4,
    "verbose": -1,
}


def main() -> None:
    train, test = load(TRAIN), load(TEST)
    held = train[:, 0] % 5 == 0
    x, y = features(train), train[:, 1]
    # Les négatifs sont sous-échantillonnés ; le classement n'en dépend pas.
    model = lgb.train(
        PARAMETERS, lgb.Dataset(x[~held], y[~held]), 800,
        valid_sets=[lgb.Dataset(x[held], y[held])],
        callbacks=[lgb.early_stopping(40, verbose=False)],
    )
    model.save_model(WORK / "modele.txt")
    print(f"{model.best_iteration} arbres, {len(x)} lignes, {int(y.sum())} positives")

    def report(name: str, score: np.ndarray) -> None:
        hits = []
        for p in np.unique(test[:, 0]):
            rows = np.where(test[:, 0] == p)[0]
            ranked = test[rows, 1][np.argsort(-score[rows], kind="stable")]
            hits.append([float(ranked[:k].sum()) for k in TOPS])
        means = dict(zip(TOPS, np.mean(hits, 0).round(1).tolist(), strict=True))
        print(f"{name} : clés justes par puzzle selon la taille du top {means}")

    print(len(np.unique(test[:, 0])), "puzzles de test sur", len(puzzle_rows()))
    report("modèle", model.predict(features(test)))
    report("niveau puis nombre de façons", -test[:, 2] * 100 + test[:, 3])
    report("plus petites valeurs", -test[:, 4])
    report("hasard", np.random.default_rng(0).random(len(test)))


if __name__ == "__main__":
    main()
