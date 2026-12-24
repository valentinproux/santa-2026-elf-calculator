from elfcalc.graphe import key_values, parse_solver_line, prune, recipes, solver_line
from elfcalc.verifier import Puzzle, verify_program

PUZZLE = Puzzle("p", (2, 3), (11, 30), 100)
# 5 sert deux fois, 6 une fois, 9 jamais.
PROGRAM = [["+", 0, 1, 2], ["*", 0, 1, 3], ["*", 1, 1, 4], ["+", 2, 3, 5], ["*", 2, 3, 6]]


def test_recipes_and_key_values():
    assert recipes(PUZZLE, PROGRAM)[11] == ("+", 5, 6)
    assert key_values(PUZZLE, PROGRAM) == [5, 6, 9]


def test_prune_drops_only_useless_steps():
    shorter = prune(PUZZLE, PROGRAM)
    assert shorter == PROGRAM[:2] + PROGRAM[3:]
    assert verify_program(PUZZLE, shorter) == 4


def test_solver_lines():
    assert solver_line(PUZZLE, [11]) == "p 100 2 2 3 1 11 0"
    assert parse_solver_line("p 1 + 0 1 2") == ("p", [["+", 0, 1, 2]])
