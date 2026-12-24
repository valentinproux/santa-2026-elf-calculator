# Santa 2026 - The Elf Calculator : règles

Source : pages Overview, Data et Rules de https://www.kaggle.com/competitions/santa-2026 (lues le 23/12/2026).

## Objectif

Écrire, pour 1 000 puzzles, le programme arithmétique le plus court qui produit toutes les cibles.
**Score = nombre total d'instructions sur les 1 000 programmes. Plus bas = meilleur.**
Pas de leaderboard public/privé : le classement utilise toutes les données.

## Calculatrice

- 48 registres (0 à 47). Les `starting_values` occupent les premiers registres, les autres sont indéfinis.
- Instruction `["op", i, j, d]` avec op dans `+ - * /` : lit les registres i et j, écrit le résultat dans d.
  Les deux sources sont lues avant l'écriture. i = j est permis, d peut être i ou j.
- Valeurs : entiers strictement positifs, jamais au-dessus de `value_limit` (intermédiaires compris, jusqu'à 10^18).
- Soustraction : seulement si le premier opérande est strictement supérieur au second.
- Division : doit être exacte.
- Une cible est couverte dès qu'elle apparaît dans un registre (y compris au départ), même si le registre est écrasé ensuite.
- Chaque instruction compte, même inutile. Un programme invalide fait rejeter toute la soumission.
- Limites : 4 096 instructions par programme, 128 Kio par cellule.

## Format de soumission

CSV UTF-8, deux colonnes `id,program`, les 1 000 identifiants `scored_0001` à `scored_1000` une seule fois.
`program` est un tableau JSON d'instructions, par exemple `[["/",0,0,1],["-",0,1,2]]`.
Utiliser un écrivain CSV pour échapper les guillemets. Modèle : `data/sample_submission.csv`.

## Données (dans data/)

- `puzzles.csv` : id, starting_values, targets (croissantes), value_limit, registers (48)
- `practice_puzzles.csv` : 200 puzzles non notés, + family, design_tier, lower_bound
  (familles : independent, shared, multiplicative, mixed, tiny)
- `sample_submission.csv` : programme de base valide pour chaque puzzle

Chiffres mesurés en local :
- score du programme de base : 1 490 379 (max 2 873 instructions pour un puzzle)
- borne inférieure triviale (cibles absentes du départ) : 26 898 au total
- au plus 8 valeurs de départ et 32 cibles par puzzle

## Calendrier

- Début : 18 nov. 2026
- Date limite d'inscription et de fusion d'équipes : 21 janv. 2027 (23h59 UTC)
- Soumission finale : 28 janv. 2027 (23h59 UTC)

## Limites

- 100 soumissions par jour, 2 soumissions finales sélectionnables
- Équipes de 5 maximum
- Partage privé de code interdit hors équipe (partager sur le forum, avec tous les participants, est permis)
- Interdit de redistribuer les données du concours à des non-participants
- Données externes et LLM permis s'ils sont raisonnables d'accès (voir règles, section 6)
- Les gagnants doivent publier leur code en open source (CC BY 4.0 ou Apache 2.0) et un write-up

## Prix

Total 50 000 $ : 12 000 / 10 000 / 10 000 / 8 000 + prix Rudolph 10 000 $ (1re place le plus longtemps).

## Contexte du classement (23/12/2026)

- Meilleur score : 118 811. Le top 10 est entre 118 811 et 120 796.
- Environ 7 265 équipes.
