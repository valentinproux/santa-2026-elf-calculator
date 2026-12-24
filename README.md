# Santa 2026 : The Elf Calculator

Solveurs, vérificateur et expériences pour le concours Kaggle
[Santa 2026 : The Elf Calculator](https://www.kaggle.com/competitions/santa-2026).

Le but : pour 1 000 puzzles, écrire le programme arithmétique le plus court qui produit de grands nombres cibles à
partir de quelques petites valeurs, avec 48 registres et les opérations `+ - * /`. Le score est le nombre total
d'instructions, le plus bas possible.

## Résultats au 24 décembre 2026

| Programmes | Instructions |
|---|---|
| Programme de base fourni par le concours | 1 490 379 |
| Notre recherche locale, depuis notre solveur glouton | 157 575 |
| Notre constructeur, de zéro | 142 972 |
| Base publique reprise | 123 871 |
| **Meilleur total, vérifié en local** | **123 806** |
| Premier du classement Kaggle le 23 décembre | 118 811 |

**D'où vient le 123 806.** 998 des 1 000 programmes viennent d'autres participants, qui les ont publiés. Les
2 autres ont été raccourcis ici d'une instruction chacun, à partir de programmes publics et avec un moteur public. Les
auteurs et les licences sont dans [NOTICE.md](NOTICE.md). Rien n'a été soumis à Kaggle.

## Organisation

| Dossier | Contenu |
|---|---|
| [`src/elfcalc`](src/elfcalc) | Vérificateur, score, fusion, solveur glouton, recherche locale, recuit, détection de pivots |
| [`src/zero`](src/zero/README.md) | Constructeur de zéro et recombinaison par CP-SAT |
| [`src/blocs`](src/blocs/README.md) | Refonte de gros morceaux de programme, sur le moteur de fleongg |
| [`src/registres`](src/registres/README.md) | Recuit avec un nombre de registres virtuels au choix |
| [`experiments`](experiments/README.md) | Une expérience par dossier, avec son résultat |
| [`notes`](notes) | [Règles](notes/regles.md), [journal des essais](notes/journal.md), [méthodes et impasses](notes/methodes.md) |
| [`listes`](listes/README.md) | Listes de puzzles et pivots détectés |
| [`submissions`](submissions/README.md) | Programmes de référence et leur origine |
| [`tests`](tests) | Tests unitaires |

Pour comprendre ce qui marche et ce qui ne marche pas, commencer par [notes/methodes.md](notes/methodes.md).

## Installation

Python 3.10 ou plus récent et un compilateur C++.

```bash
python -m venv .venv && source .venv/bin/activate
pip install -r requirements.txt
```

Télécharger ensuite les données du concours : voir [data/README.md](data/README.md).

## Utilisation

```bash
export PYTHONPATH=src

# Vérifier un fichier et afficher son total
python -m elfcalc.score submissions/base_123806.csv

# Résoudre avec le solveur glouton, puis améliorer par recherche locale
python -m elfcalc.greedy --out submissions/essai.csv
python -m elfcalc.improve --sub submissions/essai.csv --rounds 1 --seconds 30

# Garder le plus court programme de chaque puzzle
python -m elfcalc.merge --out submissions/fusion.csv nous=submissions/essai.csv base=submissions/base_123806.csv
```

Les solveurs de `src/elfcalc` et `src/zero` se compilent au premier lancement, dans `build/`. Les autres outils C++ se
compilent avec `make`.

| Code | Linux x86-64 | Mac Apple Silicon |
|---|---|---|
| `src/elfcalc` | oui | oui |
| `src/blocs`, `experiments/echanges`, `experiments/prets` | oui | non |
| `src/zero`, `src/registres`, `experiments/gros_hasard` | avec AVX-512 | non |

## Tests

```bash
make test    # les tests de src/zero sont ignorés sans AVX-512
make lint
```
