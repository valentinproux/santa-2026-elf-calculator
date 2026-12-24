"""Lecture des candidates produites par candidats.cpp et caractéristiques du modèle.

Une ligne de g<k>.bin contient 20 flottants : puzzle, étiquette, niveau, log2 du nombre de façons,
log2 de la valeur, log2 de la limite, nombres de cibles et de départs, puis les mesures liées aux cibles.
"""

from __future__ import annotations

import numpy as np
from exporter import WORK

TRAIN, TEST = range(32), range(36, 40)


def load(parts) -> np.ndarray:
    return np.concatenate([np.fromfile(WORK / f"g{k}.bin", "f4").reshape(-1, 20) for k in parts])


def features(x: np.ndarray) -> np.ndarray:
    targets = x[:, 6:7]
    return np.hstack([x[:, 2:19], x[:, 9:14] / targets, x[:, 14:15] / targets, x[:, 4:5] / x[:, 5:6]])


def puzzle_rows() -> list[list[str]]:
    return [line.split() for line in open(WORK / "data.txt")]
