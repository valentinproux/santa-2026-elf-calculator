# Journal des essais

Scores vérifiés en local avec `elfcalc.score`. Rien n'a été soumis à Kaggle.

| Date | Essai | Total | Remarques |
|---|---|---|---|
| 23/12 | Programme de base fourni | 1 490 379 | `sample_submission.csv` |
| 23/12 | Solveur glouton (`elfcalc.greedy`), un essai par puzzle | 166 362 | |
| 23/12 | Recherche locale, étape intermédiaire | 162 057 |  |
| 24/12 | Recherche locale (`elfcalc.improve`) depuis nos programmes | 157 575 | `submissions/recherche_locale.csv` |
| 24/12 | Construction de zéro (`zero`), 1 000 puzzles | 142 972 | 0 puzzle gagné sur la base publique, 133 égalités |
| 24/12 | Reprise de la base publique | 123 871 | auteurs dans `NOTICE.md` |
| 24/12 | Recuit et recherche locale depuis cette base | 123 871 | 0 gain, même en 3 min 40 par puzzle |
| 24/12 | Course de zéro autour des pivots (`elfcalc.race`), 42 puzzles structurés | - | 3 égalités avec la base, aucun battu |
| 24/12 | Refonte de programmes entiers (`blocs`) | 123 869 | gains sur `scored_0349` et `scored_0552` |
| 24/12 | Fusion avec HYPERWALK de Sefa Çiçek (123 813) | **123 806** | 40 puzzles plus courts, dont 25 structurés |
| 24/12 | `walk` : températures, durées, valeurs imposées, 122 départs indépendants | 123 806 | 0 gain |
| 24/12 | `walk` : 40 programmes HYPERWALK, 5 essais de 5 min chacun (16,7 h-thread) | 123 806 | 0 gain, pour 3 à 4 attendus au rendement publié |
| 24/12 | Registres virtuels, échanges exacts, gros puzzles au hasard, valeurs clés, prêts | 123 806 | 0 gain, voir [methodes.md](methodes.md) |
