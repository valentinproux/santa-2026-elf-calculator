# Registres virtuels

Recuit sur l'ensemble des valeurs avec un nombre de registres au choix, puis retour à 48.

- `ensemble.cpp`, `profond.hpp` : le moteur. AVX-512 et `libhwy-dev` : `make build/ensemble`.
- `ordonnancer.py` : cherche avec CP-SAT un ordre qui tient dans un nombre de registres donné (demande `ortools`).
- `programmes.py` : conversions entre instructions sur registres et étapes sur valeurs.

## Mesures (24/12/2026)

| Essai | Résultat |
|---|---|
| Base publique, 294 puzzles presque saturés, 8 s, registres illimités | 0 gain |
| Base publique, 48 programmes les plus longs, 40 s | 0 gain |
| Depuis notre recherche locale, 24 puzzles saturés, 8 s : 48 / 64 / 128 / illimité | 5 449 / 5 447 / 5 436 / 5 439 |

Les registres ne sont pas le verrou quand on affine (environ 0,2 %, une graine). Construire de zéro avec
128 registres n'a pas été essayé.
