# Expériences

Aucune n'a raccourci la base à 123 806. Chaque dossier dit ce qui a été testé et mesuré ; la synthèse est dans
[notes/methodes.md](../notes/methodes.md). Les commandes se lancent depuis la racine du dépôt, après `make`, et
écrivent dans `build/`.

| Dossier | Question | Réponse |
|---|---|---|
| [`echanges`](echanges/README.md) | Peut-on remplacer 3 valeurs par 2 ? | Non, sur 866 puzzles |
| [`gros_hasard`](gros_hasard/README.md) | Une cible coûteuse a-t-elle une recette en 5 instructions ? | Aucune sur 66 |
| [`valeurs_cles`](valeurs_cles/README.md) | Choisir d'abord les valeurs les plus réutilisées aide-t-il ? | Oui, mais on ne sait pas les trouver |
| [`apprentissage`](apprentissage/README.md) | Un modèle peut-il deviner ces valeurs ? | Un peu, trop peu pour battre la base |
| [`prets`](prets/README.md) | Libérer des cibles ou recuire plusieurs copies aide-t-il ? | Non |
| [`borne_comptage.py`](borne_comptage.py) | Quelle longueur est plausible pour des cibles au hasard ? | Voir ci-dessous |

`borne_comptage.py` estime, par un argument de comptage, la longueur à partir de laquelle un programme a des chances
d'exister. Sur les 249 puzzles « indépendants », la base fait 44 202 instructions et l'estimation va de 37 916 à 41 473
selon les hypothèses. Ce n'est pas une borne prouvée.
