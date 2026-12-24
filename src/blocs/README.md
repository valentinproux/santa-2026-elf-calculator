# Ruine et reconstruction de gros morceaux

Moteur : `slow cooling` de fleongg (Kaggle `fleongg/santa-2026-slow-cooling-engine-and-programs`, Apache-2.0,
licence dans `engine/LICENSE`), repris du dépôt `zikuanqi/Santa-2026-The-Elf-Calculator`.
Modification : `engine/gcg.cpp` sait limiter les valeurs ajoutées au voisinage d'un bloc (lignes marquées « blocs »).

```bash
make build/blocs    # Linux x86-64
export PYTHONPATH=src
build/blocs --puzzles data/puzzles.csv --in submissions/base_123806.csv --out build/sortie.csv --secs 20
python src/blocs/fusion.py --base submissions/base_123806.csv --out submissions/blocs.csv build/sortie.csv
```

## Mesures (24/12/2026, 4 cœurs)

24 puzzles d'une ancienne base publique (128 091) où un programme plus court est connu, 40 s par puzzle, 3 529 instructions.
Un seul essai par réglage, donc les écarts entre lignes proches ne sont pas significatifs :

| Bloc refait | shi | Refroidissement | Gain |
|---|---|---|---|
| 20 à 30 valeurs | 2, 4, 4, 10 | 0,7 / 2 / 5 / 10 s | 0 pour chacun |
| 40 à 70 valeurs | 1 | 20 s | 3 |
| programme entier | 0,3 | 40 s | 6 |
| programme entier | 1 | 40 s | 10 (deux lancements) |
| programme entier | 3 | 40 s | 12 |

Base à 123 871 : un passage (programme entier, 20 s, shi 2) sur les 976 puzzles d'au moins 20 instructions gagne
2 instructions, sur `scored_0349` et `scored_0552`.
`scored_0051` a un ensemble de 257 valeurs (259 instructions dans la base), mais il n'a pas pu tenir dans 48 registres.
