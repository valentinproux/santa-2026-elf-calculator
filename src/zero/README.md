# Construire de zéro

`forge.cpp` construit chaque programme sans regarder la base publique : recherche en faisceau d'une cible
à partir de toutes les valeurs déjà produites, puis recuit sur l'ensemble des valeurs. Code original, AVX-512 (pas sur Mac).

```bash
PYTHONPATH=src python -m zero.run --out submissions/zero.csv --seconds 10 --pivots listes/pivots.txt
PYTHONPATH=src python -m pytest tests/test_zero.py
```

`recombine.py` réunit plusieurs programmes d'un puzzle avec CP-SAT (demande `ortools`).

## Mesures (24/12/2026, 4 cœurs)

Une seule graine par réglage, sauf mention contraire. Base : fichier public à 123 871.

| Essai | Résultat |
|---|---|
| Total de zéro, 1 000 puzzles | 142 972, valide ; 0 puzzle gagné, 133 égalités |
| 112 puzzles les plus proches, 60 s chacun | aucun gagné |
| Bénéfice cumulé (choix parmi les recettes à égalité), 4 gros puzzles, 20 s | 799 à 808, contre 793 sans |
| Recombinaison CP-SAT de 4 constructions, 16 puzzles, 15 s | 1 instruction gagnée sur nos programmes, rien face à la base |
| Départ de la base, 44 puzzles, 20 s | 0 gain |
| Polissage de nos 83 programmes à +0 ou +1 avec le moteur de `blocs`, 20 s | 1 instruction, aucun sous la base |

Les programmes de `zero.csv` viennent de plusieurs passages (7 à 100 s par puzzle) avec des versions successives du moteur.
