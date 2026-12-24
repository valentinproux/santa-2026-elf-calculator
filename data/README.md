# Données

Les fichiers du concours ne sont pas dans le dépôt : les règles interdisent de les redistribuer.
Après avoir accepté les règles sur Kaggle :

```bash
kaggle competitions download -c santa-2026 -p data && unzip data/santa-2026.zip -d data
```

On doit obtenir `puzzles.csv`, `practice_puzzles.csv` et `sample_submission.csv`.
