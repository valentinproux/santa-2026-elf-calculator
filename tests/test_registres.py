import pytest

from elfcalc.verifier import Puzzle, verify_program
from registres.programmes import compute, format_line, parse_line, to_program, to_steps

# a = 3 est relu à la fin : le garder demande un registre de plus que le recalculer.
PUZZLE = Puzzle("p", (1, 2), (3, 5, 7, 12, 15), 100, 4)
STEPS = [("+", 2, 1), ("+", 3, 2), ("+", 5, 2), ("+", 7, 5), ("+", 12, 3)]


def test_aller_retour():
    program = to_program(PUZZLE, STEPS)
    assert verify_program(PUZZLE, program) == 5
    assert [compute(*s) for s in to_steps(PUZZLE, program)] == [3, 5, 7, 12, 15]


def test_trop_de_registres():
    assert to_program(Puzzle("p", (1, 2), (3, 5, 7, 12, 15), 100, 2), STEPS) is None


def test_valeur_recalculee():
    steps = [("+", 1, 1), ("+", 2, 2), ("+", 4, 4), ("+", 1, 1), ("+", 8, 2)]
    puzzle = Puzzle("p", (1,), (10,), 100, 3)
    assert verify_program(puzzle, to_program(puzzle, steps)) == 5
    assert to_program(Puzzle("p", (1,), (10,), 100, 2), steps) is not None


def test_format():
    assert format_line(PUZZLE, STEPS).split()[:4] == ["p", "100", "2", "1"]
    assert parse_line("p 1 2 + 2 1") == ("p", 2, [("+", 2, 1)])
    assert parse_line("p -1 0") == ("p", 0, None)


def test_ordonnancer():
    pytest.importorskip("ortools")
    from registres.ordonnancer import schedule

    def solve(registers, budget):
        r = schedule(PUZZLE, STEPS, budget, 20, 2, registers=registers)
        if r.steps is None:
            return r.status
        narrow = Puzzle("p", (1, 2), PUZZLE.targets, 100, registers)
        return verify_program(narrow, to_program(narrow, r.steps))

    assert solve(4, 5) == 5
    assert solve(2, 5) == "INFEASIBLE"
