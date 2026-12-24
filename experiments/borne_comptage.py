"""Longueur à partir de laquelle un programme a des chances d'exister (premier moment).

Un ensemble de N valeurs construites depuis s départs : prod(kappa * n^2 / 2) / N! choix, n = s..s+N-1.
Chaque cible T (supposée au hasard) est touchée par une valeur donnée avec probabilité 1/(w T).
On cherche le plus petit N tel que l'espérance du nombre de programmes atteigne 1. La limite de
48 registres n'est pas comptée (elle ne peut qu'allonger). Ce n'est PAS une borne prouvée :
kappa (opérations utiles par paire) et w (étalement des valeurs) sont des estimations.
Elle ne vaut rien pour les puzzles à structure plantée.

    PYTHONPATH=src python experiments/borne_comptage.py
"""

import collections
import csv
import json
import math
import statistics

from elfcalc.verifier import read_programs


def threshold(s, targets, kappa, w):
    need = sum(math.log2(w * t) for t in targets)
    bits = 0.0
    for N in range(1, 600):
        n = s + N - 1
        bits += math.log2(kappa * max(n, 1) ** 2 / 2) - math.log2(N)
        if N >= len(targets):
            hit = sum(math.log2(N - k) for k in range(len(targets)))
            if bits + hit >= need:
                return N
    return None


def kind(row):
    t = json.loads(row["targets"])
    if max(t) < 2**14:
        return "tiny"
    return "independent" if min(t) > max(t) / 14 and len(t) > 5 else "autre"


if __name__ == "__main__":
    pr = list(csv.DictReader(open("data/practice_puzzles.csv")))
    print(
        "tri vérifié sur l'entraînement :", collections.Counter((r["family"], kind(r)) for r in pr)
    )
    G = read_programs("submissions/base_123806.csv")
    A = collections.defaultdict(list)
    for r in csv.DictReader(open("data/puzzles.csv")):
        if kind(r) != "independent":
            continue
        t = json.loads(r["targets"])
        s = len(json.loads(r["starting_values"]))
        A[round(math.log2(max(t)))].append(
            (
                len(G[r["id"]]),
                len(t),
                threshold(s, t, 4, 1),
                threshold(s, t, 3, 1),
                threshold(s, t, 3, 4),
            )
        )
    print("bits  puzzles cibles  base | seuil optimiste (k4,w1) | moyen (k3,w1) | prudent (k3,w4)")
    T = [0] * 5
    for b, v in sorted(A.items()):
        m = [statistics.mean(x[i] for x in v) for i in range(5)]
        for i in range(5):
            T[i] += sum(x[i] for x in v)
        print(f"{b:4} {len(v):7} {m[1]:6.1f} {m[0]:6.1f} | {m[2]:6.1f} | {m[3]:6.1f} | {m[4]:6.1f}")
    print("totaux", sum(map(len, A.values())), "puzzles : base", T[0], "seuils", T[2:])
