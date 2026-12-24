import subprocess

import pytest

from elfcalc import race
from elfcalc.compilation import compile_tool
from elfcalc.improve import encode
from elfcalc.verifier import Puzzle, verify_program

PUZZLE = Puzzle("p", (4, 29), (788, 8261, 6509668, 6509693, 68244121), 10**9)


def test_shortest_keeps_the_best_of_each_puzzle():
    entries = [("a", [1, 2, 3]), ("b", [1, 2]), ("a", [1]), ("a", [1, 2])]
    assert race.shortest(entries, 2) == [("a", [1]), ("a", [1, 2]), ("b", [1, 2])]


def test_race_builds_valid_programs(monkeypatch, tmp_path):
    monkeypatch.setattr(race, "STAGES", ((4, 0.5, 0.5, 0.2), (1, 0.5, 0.35, 0.14)))
    pivots = tmp_path / "pivots.txt"
    pivots.write_text("p 100  50 788 8261\n")
    found = race.race(["p"], {"p": PUZZLE}, str(pivots), 2)
    verify_program(PUZZLE, found["p"])
    assert len(found["p"]) <= 25


@pytest.mark.parametrize("targets", [(2, 3, 4, 8), (788, 8261, 6509668)])
def test_pivots_never_crashes_on_tiny_targets(targets):
    puzzle = Puzzle("p", (1, 5), targets, 10**7)
    out = subprocess.run(
        [compile_tool("pivots"), "0.1", "1"], input=encode(puzzle, []) + "\n",
        text=True, capture_output=True, check=True,
    )
    assert out.stdout.startswith("p ")
