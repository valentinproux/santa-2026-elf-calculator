# Programmes

Chaque fichier contient 1 000 programmes valides au format Kaggle. Aucun n'a été soumis.

| Fichier | Instructions | Contenu |
|---|---|---|
| `base_123806.csv` | 123 806 | Meilleur total. Surtout des programmes publics d'autres participants |
| `zero.csv` | 142 972 | Construits de zéro par `src/zero`, sans programme public |
| `recherche_locale.csv` | 157 575 | Solveur glouton puis recherche locale (`src/elfcalc`) |

L'origine de chaque programme de `base_123806.csv` est dans `base_123806.csv.origins.csv`. Les auteurs et les
licences sont dans [NOTICE.md](../NOTICE.md).

Vérifier un fichier : `PYTHONPATH=src python -m elfcalc.score submissions/base_123806.csv`
