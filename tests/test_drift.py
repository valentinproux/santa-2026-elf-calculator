import sys

from elfcalc import drift
from elfcalc.improve import save
from elfcalc.verifier import load_puzzles, read_programs, score_submission


def test_drift_never_lengthens_and_stays_valid(monkeypatch, tmp_path):
    puzzles = tmp_path / "puzzles.csv"
    puzzles.write_text(
        "id,starting_values,targets,value_limit,registers\n" + 'p,"[4, 29]","[8, 16, 37]",100000,48\n'
    )
    start = [["+", 0, 0, 2], ["+", 0, 0, 3], ["+", 2, 3, 4], ["+", 2, 1, 5]]
    sub = tmp_path / "s.csv"
    save(sub, {"p": start})
    monkeypatch.setattr(sys, "argv", [
        "drift", "--puzzles", str(puzzles), "--sub", str(sub), "--state", str(tmp_path / "d.csv"),
        "--seconds", "0.2", "--threads", "1", "--hours", "0.0002",
    ])
    drift.main()
    score_submission(load_puzzles(puzzles), sub)
    assert len(read_programs(sub)["p"]) == 3
