# Apprendre à reconnaître les valeurs clés

Un modèle LightGBM classe les valeurs atteignables en 4 opérations au plus depuis les départs, pour repérer les 40 plus
réutilisées de la base. 817 puzzles, dont 80 gardés à part pour le test.

```bash
make build/candidats
export PYTHONPATH=src
python experiments/apprentissage/exporter.py
# Apprentissage : parts 0 à 31, 3 000 valeurs non clés par puzzle. Test : parts 36 à 39, toutes les valeurs.
for k in $(seq 0 31); do build/candidats build/apprentissage/g$k.bin 40 $k 3000 4; done
for k in $(seq 36 39); do build/candidats build/apprentissage/g$k.bin 40 $k 0 4; done
python experiments/apprentissage/entrainer.py
python experiments/apprentissage/injecter.py
```

Le nombre de valeurs non clés gardées lors de l'essai d'origine n'a pas été noté : 3 000 est un exemple.

## Résultats (24/12/2026)

Il y a environ 29 000 candidates par puzzle, qui contiennent 42 % des 40 valeurs clés. En 5 opérations : 765 000
candidates et 56 % (11 puzzles).

| Clés justes par puzzle | 20 premières | 40 premières | 300 premières |
|---|---|---|---|
| Modèle | 4,4 | 6,1 | 11,7 |
| Valeurs les plus petites | 3,9 | 5,2 | 10,3 |
| Hasard | 0,0 | 0,1 | 0,8 |

Données au constructeur sur 24 puzzles de test (3 127 instructions dans la base), 8 s, écart total :

| Essai | Écart |
|---|---|
| Constructeur seul, trois graines | +866, +882, +850 |
| 10 premières du modèle, trois graines | +821, +809, +843 |
| 20 premières du modèle, une graine | +903 |
| Classement parfait, une graine | +569 |

L'aide est réelle mais petite, et même un classement parfait reste loin de la base.
