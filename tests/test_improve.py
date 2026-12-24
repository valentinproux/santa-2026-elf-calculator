import shutil
import subprocess

import pytest

from elfcalc.compilation import compile_tool
from elfcalc.improve import encode
from elfcalc.verifier import Puzzle, verify_program

pytestmark = pytest.mark.skipif(shutil.which("c++") is None, reason="compilateur C++ absent")


def test_never_longer_and_always_valid():
    p = Puzzle("p", (4, 22), (97, 1234, 98765, 98787), 200_000)
    # Un programme volontairement mauvais : +1 répété à partir de 4/4.
    slow = [["/", 0, 0, 2], ["+", 0, 2, 3]] + [["+", 3, 2, 3]] * 92
    start = Puzzle("p", p.starting_values, (97,), p.value_limit)
    assert verify_program(start, slow) == 94
    out = subprocess.run(
        [str(compile_tool("lns")), "0.5", "4", "1", "1", "0.02", "1"],
        input=encode(start, slow) + "\n" + encode(p, []) + "\n",
        capture_output=True, text=True, check=True,
    ).stdout.splitlines()
    for line, puzzle in zip(out, (start, p), strict=True):
        _, _, *r = line.split()
        program = [[r[k], *map(int, r[k + 1 : k + 4])] for k in range(0, len(r), 4)]
        assert 0 < verify_program(puzzle, program) < 15
