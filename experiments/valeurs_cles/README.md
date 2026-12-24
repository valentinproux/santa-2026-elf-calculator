# Choisir d'abord les valeurs clés

Une valeur clé est une valeur intermédiaire très réutilisée. On l'ajoute aux cibles du constructeur `src/zero`.

```bash
export PYTHONPATH=src
python experiments/valeurs_cles/instances.py
W=build/valeurs_cles
for s in 21 22 23 24 25 26; do build/forge 8 $s 2 0.4 0.15 1 < $W/K0.in > $W/S$s.out; done
build/forge 8 21 2 0.4 0.15 1 < $W/H40.in > $W/H40.out
python experiments/valeurs_cles/bilan.py $W/ids.json $W/S21.out $W/H40.out
python experiments/valeurs_cles/recouvrement.py $W/S2?.out
python experiments/valeurs_cles/croisement.py
```

`build/forge` est compilé au premier lancement de `python -m zero.run`.

## Résultats (24/12/2026)

12 puzzles, 1 732 instructions dans la base, une graine par essai. Écart total à la base, après retrait des
instructions inutiles et vérification des cibles :

| Essai | Temps par puzzle | Écart |
|---|---|---|
| Constructeur seul | 8 s | +410 |
| Avec 10 / 20 / 40 valeurs clés prises dans la base | 8 s | +304 / +223 / +157 |
| Avec 20 valeurs de la base tirées au hasard | 8 s | +480 |
| Avec 40 valeurs de la base tirées au hasard | 8 s | 2 puzzles sans programme |
| Valeurs cherchées sans la base (`croisement.py`) | 72 s | +345 |
| Constructeur seul | 72 s | +326 |
| Constructeur 4 s, puis recuit de fleongg | 76 s | +291 |

Cinq constructions indépendantes ne contiennent que 2 à 7 des 40 valeurs clés (8 puzzles mesurés) : les croiser ne
peut pas les retrouver.
