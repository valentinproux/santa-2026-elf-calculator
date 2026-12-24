# Prêts de cibles et recuit de population

Deux variantes du moteur de fleongg (Apache-2.0, voir [NOTICE.md](../../NOTICE.md)). `walk.patch` est appliqué à une copie
du moteur de `src/blocs` pendant la compilation.

- `--k K` : libère K cibles, refroidit, puis les refait. `--k 0` est le recuit normal.
- `--pa R` : refroidit R copies ensemble et les rééchantillonne à chaque palier.

```bash
make build/prets
build/prets --puzzles data/puzzles.csv --in submissions/base_123806.csv --out build/prets.csv \
    --ids scored_0016,scored_0047 --secs 12 --threads 4 --k 4
```

## Résultats (24/12/2026)

| Essai | Recuit normal | Variante |
|---|---|---|
| Prêts, `banc_40`, 12 s, écart final moyen (deux graines pour le recuit) | 2,33 et 2,08 | k=1 : 2,88 ; k=4 : 2,73 ; k=10 : 3,00 |
| Population, 40 puzzles depuis l'ancienne base à 128 091, 12 s, instructions gagnées | 15 et 10 | 4 copies : 11 et 9 ; 12 copies : 9 |

Le recuit de population semblait meilleur sur l'écart final (0,47 et 0,15), mais c'est trompeur : des copies restent
simplement au point de départ.

Recuit normal sur les puzzles de `listes/ecarts_connus.csv` : un essai de 5 min sur 51 des 52 (4,25 heures-cœur), 0 gain.
Les résultats des 39 derniers puzzles sont dans `journal_ecarts_connus.txt`.
