# Méthodes, mesures et impasses

État au 24 décembre 2026. Sauf mention contraire, chaque mesure vient d'une seule graine : les petits écarts ne
sont pas significatifs, et « 0 gain » ne prouve pas qu'un programme plus court n'existe pas.

## Ce qu'on retient

1. **Le meilleur total vient surtout du travail des autres.** 123 806 dont 998 programmes publics. Nos solveurs,
   seuls, arrivent à 142 972.
2. **Le polissage est presque épuisé.** Rendements publiés sur Kaggle : 7 à 21 instructions pour 100 heures-cœur.
   Le premier du classement était à 118 811 le 23 décembre : ce rythme ne comble pas l'écart de 5 000.
3. **Le point de départ compte plus que la durée du recuit.** Un recuit garde 65 à 95 % des valeurs de départ, même
   à chaud. Les programmes plus courts sont loin des nôtres, pas à un petit échange près.
4. **Le verrou est le choix des valeurs clés.** Donner au constructeur 40 valeurs intermédiaires de la base fait
   tomber son écart de +410 à +157 sur 12 puzzles. Nous n'avons pas trouvé comment les deviner sans la base.

## Comment les puzzles semblent construits

Lecture la plus plausible, d'après les 200 puzzles d'entraînement : les cibles structurées valent
`k × (produit de valeurs cachées) + c`, parfois imbriqué. C'est une hypothèse, pas une preuve.

- Les écarts `c` ressemblent à du hasard : pas plus de coïncidences qu'avec des départs mélangés.
- Les grandes valeurs cachées ne sont pas particulièrement friables.
- `sample_submission.csv` ne révèle rien : c'est une construction binaire.
- Dans la famille partagée, 460 des 715 cibles sont déjà obtenues par une multiplication dans la base.

Rien n'indique donc un programme caché beaucoup plus court à reconstituer.

## Pistes testées

### Reconstruire de gros blocs : 2 instructions gagnées

Code et mesures : [`src/blocs`](../src/blocs/README.md). Geler le reste du programme ne marche pas : des blocs de
20 à 30 valeurs ne gagnent rien, le programme entier gagne 6 à 12 instructions sur le banc de 24 puzzles.
Un passage sur 976 puzzles (20 s chacun, environ 85 min sur 4 cœurs) a donné 2 instructions.

### Construire de zéro : 142 972

Code et mesures : [`src/zero`](../src/zero/README.md). 133 égalités avec la base publique et aucune victoire, y compris
à 60 s sur les 112 puzzles les plus proches. L'écart moyen est de 10 % sur les 410 puzzles structurés et de 19 % sur
les 590 autres. On en avait déduit que la base était presque optimale sur les puzzles structurés ; c'était faux,
car HYPERWALK en a ensuite raccourci 25.

### Plus de registres virtuels : 0 gain

Code : [`src/registres`](../src/registres/README.md). Même sans limite de registres, aucun puzzle ne bat la base. Les
48 registres coûtent environ 0,2 % en affinage. Cas piège : `scored_0051` a 258 valeurs distinctes pour
259 instructions, mais la base en recalcule une volontairement, faute de place.

### Échanger 3 valeurs contre 2 : 0 gain

Code : [`experiments/echanges`](../experiments/echanges/README.md). Recherche exacte sur 866 puzzles, dont 554 parcourus
en entier. L'outil retrouve 14 raccourcis sur 17 programmes rallongés exprès. Mais sur 27 programmes de `zero.csv`
connus pour être trop longs de 1 à 6 instructions, il n'en améliore aucun : un optimum local n'est pas un programme court.

### Gros puzzles au hasard : 0 gain

Code : [`experiments/gros_hasard`](../experiments/gros_hasard/README.md). Aucune des 66 cibles testées dont le cône
coûte 6 ou 7 n'a de recette en 5 instructions. Sur les 65 instructions gagnées par les moteurs publics depuis 123 871, 3 seulement
concernaient ces 134 puzzles.

### Valeurs clés : aide réelle, mais inutilisable à l'aveugle

Code : [`experiments/valeurs_cles`](../experiments/valeurs_cles/README.md) et
[`experiments/apprentissage`](../experiments/apprentissage/README.md). Croiser des constructions indépendantes ne les
retrouve pas (2 à 7 sur 40). Un modèle appris en place 6,1 dans ses 40 premières, contre 5,2 en prenant simplement les
plus petites valeurs.

### Recuit de population et prêts de cibles : 0 gain

Code : [`experiments/prets`](../experiments/prets/README.md). Ni l'un ni l'autre ne fait mieux que le recuit normal.

## Pièges de mesure

- L'écart final moyen flatte les méthodes à plusieurs copies : une copie peut rester au point de départ.
  Juger depuis un départ plus faible, avec des gains connus.
- Un constructeur peut rendre un programme incomplet, qui paraît plus court. Toujours vérifier les cibles.
- Pour savoir si une valeur est « à une instruction » de l'ensemble, il faut compter au moins deux façons :
  `x = u op w` l'est toujours à travers `u`. Corriger ce filtre a donné environ 20 fois plus de mouvements acceptés
  dans `ensemble.cpp`.

## Pistes ouvertes

1. Les 52 puzzles où une longueur plus courte est publiée (`listes/ecarts_connus.csv`, 71 instructions). Un seul des
   5 essais prévus de 5 min a été fait, sans gain. Compter environ 22 heures-cœur pour les cinq.
2. Faire évoluer les mouvements et les températures du moteur, en jugeant sur les gains depuis l'ancien
   fichier public à 128 091.
3. Une autre source de valeurs clés : c'est la seule piste qui pourrait rapporter des milliers d'instructions, et rien
   ne prouve encore qu'elle marche.
4. Une valeur auxiliaire commune à plusieurs cibles à la fois, pour les gros puzzles au hasard.
