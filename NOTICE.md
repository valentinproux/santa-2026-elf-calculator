# Crédits et licences

## Code repris

| Chemin | Auteur et source | Licence |
|---|---|---|
| `src/blocs/engine/` | `fleongg`, moteur « slow cooling », [Kaggle](https://www.kaggle.com/datasets/fleongg/santa-2026-slow-cooling-engine-and-programs), repris du dépôt [zikuanqi/Santa-2026-The-Elf-Calculator](https://github.com/zikuanqi/Santa-2026-The-Elf-Calculator) | Apache-2.0, texte dans `src/blocs/engine/LICENSE` |

Fichiers de ce moteur modifiés ici :

- `src/blocs/engine/gcg.cpp` : les valeurs ajoutées peuvent être limitées au voisinage d'un bloc (lignes marquées « blocs ») ;
- `experiments/prets/walk.patch` : modification de `walk.h` appliquée à la compilation de `experiments/prets`.

`src/blocs/blocs.cpp`, `experiments/prets/prets.cpp` et `experiments/gros_hasard/sonde.cpp` s'appuient sur ce moteur.
Le reste du code est original.

## Programmes de `submissions/base_123806.csv`

998 des 1 000 programmes viennent tels quels d'autres participants. Les 2 autres ont été raccourcis ici, à partir de
programmes publics et avec le moteur de fleongg. Le détail par puzzle est dans `submissions/base_123806.csv.origins.csv`.

- **958 programmes** : fichier `submission.csv` (123 871) du dépôt
  [zikuanqi/Santa-2026-The-Elf-Calculator](https://github.com/zikuanqi/Santa-2026-The-Elf-Calculator), Apache-2.0,
  lui-même une fusion des sources publiques listées plus bas.
- **40 programmes** : `best_programs.csv` de HYPERWALK, par Sefa Çiçek
  ([Kaggle](https://www.kaggle.com/datasets/sefacicek46/santa-2026-hyperwalk-programs-127988), Apache-2.0),
  version du 24/12/2026. L'auteur y crédite goodpjw2008, ozertuu, kindasomethin, alexchilton, viktorbarbarich,
  mahdiseddigh, jinusun, asteriospanoras, dennis6886, Su-YongAn, ishankarnick, prvsiyan et zhurunda.
- **2 programmes** (`scored_0349`, `scored_0552`) : raccourcis d'une instruction chacun avec `src/blocs`.

Sources publiques de la base à 123 871, telles que citées par son auteur :

| Source Kaggle | Licence affichée |
|---|---|
| `ishankarnick/santa-2026-frontier-programs` | Apache-2.0 |
| `alexchilton/santa-2026-rudolph-programs` | CC0-1.0 |
| `georgymamarin/santa-2026-two-program-lineages` | aucune lors du relevé |
| `ozertuu/santa-2026-sota-portfolio-programs` | Apache-2.0 |
| `evgendvorkin/santa-2026-arithmetic-program-atlas` | Apache-2.0 |
| `goodpjw2008/santa-2026-dag-lns-programs` | Apache-2.0 |
| `leoprovorov/santa-2026-ice-and-fire-programs` | aucune lors du relevé, CC0 affiché le 24/12/2026 |
| `sefacicek46/santa-2026-hyperwalk-programs-127988` | Apache-2.0 |
| `viktorbarbarich/santa-2026-value-graph-lns-programs` | aucune lors du relevé |
| `fleongg/santa-2026-slow-cooling-engine-and-programs` | Apache-2.0 |
| `raunakdey07/santa-2026-solver` | Apache-2.0 |
| `zhurunda/santa-2026-verified-frontier-programs` | CC0-1.0 |

S'y ajoutent des notebooks publics : `kirilltym/124-518-find-a-shortcut-from-scratch-on-cpu`,
`goodpjw2008/santa-2026-deep-rebuild-annealing-*`, `minoriendou/*` et `leoprovorov/*`.

**Encore à clarifier, et à régler avant toute soumission** : les licences de `georgymamarin` et de `viktorbarbarich`.

## Longueurs publiées

`listes/ecarts_connus.csv` cite, ligne par ligne, l'auteur de chaque longueur.

## Données du concours

`puzzles.csv`, `practice_puzzles.csv` et `sample_submission.csv` appartiennent à l'organisateur et ne sont pas redistribués.
