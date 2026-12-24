import random
from pathlib import Path

import pytest

from elfcalc.verifier import Puzzle, verify_program

if not Path("/proc/cpuinfo").exists() or "avx512dq" not in Path("/proc/cpuinfo").read_text():
    pytest.skip("forge demande AVX-512", allow_module_level=True)

from zero.run import forge


def random_puzzle(name, starts, bits, count, seed):
    rng = random.Random(seed)
    targets = sorted({rng.getrandbits(bits) | 1 << (bits - 1) for _ in range(count)})
    return Puzzle(name, tuple(starts), tuple(targets), 4 << bits)


def test_programmes_valides():
    puzzles = [
        random_puzzle("a", [3, 7], 20, 6, 1),
        random_puzzle("b", [1547], 40, 8, 2),  # une seule valeur de départ
        random_puzzle("c", [5, 11, 900], 57, 6, 3),
        Puzzle("d", (4, 9), (4,), 100),  # déjà résolu
    ]
    found = dict(forge(puzzles, seconds=1, threads=2))
    assert set(found) == set("abcd")
    assert found["d"] == []
    for p in puzzles:
        verify_program(p, found[p.id])
    assert len(found["a"]) < 30


def test_recombinaison():
    pytest.importorskip("ortools")
    from zero.recombine import recombine

    p = Puzzle("r", (2, 3), (12, 25), 1000)
    long = [["+", 0, 1, 2], ["*", 0, 0, 3], ["*", 3, 1, 4], ["*", 2, 2, 5]]
    other = [["*", 0, 1, 2], ["*", 2, 0, 3], ["+", 0, 1, 4], ["*", 4, 4, 5]]
    program, size, proven = recombine(p, [long, other], seconds=5)
    assert proven and size == len(program) == 4
    assert verify_program(p, program) == 4
