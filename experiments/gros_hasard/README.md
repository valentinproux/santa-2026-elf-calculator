# Gros puzzles au hasard

- `probe5.h` : recherche exhaustive (AVX-512) de toutes les façons en arbre d'obtenir une cible en 5 instructions au
  plus, à partir d'un ensemble de valeurs.
- `test5.cpp` : lance cette recherche sur les lignes produites par `jobs.py`.
- `sonde.cpp` : refroidissements courts avec le moteur de fleongg, puis la recherche sur les cibles coûteuses.
- `cones.py` : taille du cône exclusif de chaque cible, c'est-à-dire ce qu'on économiserait en la retirant.

```bash
make build/test5 build/sonde
export PYTHONPATH=src
python experiments/gros_hasard/cones.py
python experiments/gros_hasard/jobs.py real 6 tous | build/test5 4
```

## Résultats (24/12/2026)

- Contrôle : 39 recettes connues en 5 instructions retrouvées sur 40.
- 66 cibles de cône 6 ou 7 testées : aucune n'a de recette en 5.
- `sonde`, 8 puzzles, 50 s : 0 gain. La marche change 7 à 13 % des valeurs sans ouvrir de cône moins cher.
- Refroidissement du programme entier (`src/blocs`), 8 puzzles, 150 s : 0 gain, fins entre +0 et +3.
