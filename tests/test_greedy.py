import shutil

import pytest

from elfcalc.greedy import solve
from elfcalc.verifier import Puzzle, verify_program

pytestmark = pytest.mark.skipif(shutil.which("c++") is None, reason="compilateur C++ absent")


def test_programs_are_valid_and_short():
    puzzles = {
        "a": Puzzle("a", (3, 6), (9, 18), 100),
        "b": Puzzle("b", (5,), (5,), 5),
        "c": Puzzle("c", (4, 22), (97, 1234, 98765), 200_000),
    }
    programs = solve(puzzles, seconds=0, threads=1)
    lengths = {k: verify_program(p, programs[k]) for k, p in puzzles.items()}
    assert lengths["a"] == 2
    assert lengths["b"] == 0
    assert lengths["c"] < 20
