# Échanges exacts « 3 valeurs contre 2 »

`echanges.cpp` retire 1, 2 ou 3 valeurs intermédiaires d'un programme et cherche à les remplacer par une de moins.

```bash
make build/echanges
export PYTHONPATH=src
# 25 secondes par puzzle, 4 threads
python experiments/echanges/enc.py submissions/base_123806.csv listes/flous_401.txt \
    | build/echanges 25 4 > build/ensembles.txt 2> build/journal.txt
# Remettre un ensemble trouvé dans 48 registres
python experiments/echanges/recon.py build/ensembles.txt submissions/base_123806.csv
# Contrôle sur des programmes rallongés exprès
python experiments/echanges/dmg.py | build/echanges 25 4
```

## Résultats (24/12/2026, base à 123 806)

| Puzzles | Parcourus en entier | Gain |
|---|---|---|
| 396 flous, limités à 25 à 45 s | 207 | 0 |
| 470 autres, limités à 15 s | 347 | 0 |
| Contrôle : 17 programmes rallongés d'une valeur | - | 14 raccourcis retrouvés |

Les 134 puzzles de `hasard_134.txt` n'ont pas été parcourus. Les journaux complets sont dans `journaux/`.

## Limites

Seuls les triplets liés (relation ou valeur commune) sont essayés. Un cas à une seule valeur cassée, à reconstruire en
3 étapes, est laissé de côté. La recherche s'arrête au temps limite (« partial » dans le journal).
