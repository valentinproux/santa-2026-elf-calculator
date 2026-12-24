from pathlib import Path

import pytest

from elfcalc.verifier import (
    MAX_CELL_BYTES,
    InvalidProgram,
    InvalidSubmission,
    Puzzle,
    load_puzzles,
    parse_program,
    score_submission,
    verify_program,
    write_submission,
)

DATA = Path(__file__).parents[1] / "data"


def puzzle(start=(3, 6), targets=(9,), limit=100):
    return Puzzle("p", tuple(start), tuple(targets), limit)


@pytest.mark.parametrize(
    "op,target", [("+", 9), ("*", 18), ("-", 3), ("/", 2)]
)
def test_operations(op, target):
    assert verify_program(puzzle(targets=[target]), [[op, 1, 0, 2]]) == 1


def test_example_from_rules():
    # 5/5 = 1, puis 5-1 = 4
    assert verify_program(puzzle([5], [1, 4]), [["/", 0, 0, 1], ["-", 0, 1, 2]]) == 2


def test_sources_read_before_write():
    assert verify_program(puzzle([3], [6, 36]), [["+", 0, 0, 0], ["*", 0, 0, 0]]) == 2


def test_overwritten_target_stays_covered():
    assert verify_program(puzzle(targets=[9, 12]), [["+", 0, 1, 2], ["+", 1, 1, 2]]) == 2


def test_overwritten_value_is_gone():
    with pytest.raises(InvalidProgram, match="cible"):
        verify_program(puzzle([3], [9]), [["+", 0, 0, 0], ["+", 0, 0, 0]])


def test_starting_value_covers_target():
    assert verify_program(puzzle(targets=[3]), []) == 0


def test_useless_instructions_count():
    assert verify_program(puzzle(targets=[3]), [["+", 0, 0, 2]] * 5) == 5


def test_value_limit_is_inclusive():
    assert verify_program(puzzle(targets=[9], limit=9), [["+", 0, 1, 2]]) == 1
    with pytest.raises(InvalidProgram, match="value_limit"):
        verify_program(puzzle(targets=[9], limit=8), [["+", 0, 1, 2]])


def test_limit_applies_to_intermediates():
    with pytest.raises(InvalidProgram, match="value_limit"):
        verify_program(puzzle(targets=[3], limit=17), [["*", 0, 1, 2]])


@pytest.mark.parametrize(
    "instruction,reason",
    [
        (["-", 0, 1, 2], "non positive"),
        (["-", 0, 0, 2], "non positive"),
        (["/", 0, 1, 2], "non exacte"),
        (["+", 0, 2, 3], "indéfini"),
        (["+", 0, 1, 48], "registre"),
        (["+", -1, 1, 2], "registre"),
        (["+", 0, True, 2], "registre"),
        (["+", 0, 1.0, 2], "registre"),
        (["%", 0, 1, 2], "inconnue"),
        ([["+"], 0, 1, 2], "inconnue"),
        (["+", 0, 1], "format"),
        ("+012", "format"),
    ],
)
def test_invalid_instructions(instruction, reason):
    with pytest.raises(InvalidProgram, match=reason):
        verify_program(puzzle(), [instruction])


def test_last_register_is_usable():
    assert verify_program(puzzle(), [["+", 0, 1, 47]]) == 1


def test_missing_target():
    with pytest.raises(InvalidProgram, match="cible"):
        verify_program(puzzle(targets=[9, 50]), [["+", 0, 1, 2]])


def test_instruction_count_limit():
    p = puzzle(targets=[3])
    assert verify_program(p, [["+", 0, 0, 2]] * 4096) == 4096
    with pytest.raises(InvalidProgram, match="4097"):
        verify_program(p, [["+", 0, 0, 2]] * 4097)


@pytest.mark.parametrize("cell", ["", "[", "{}", "3"])
def test_unreadable_cells(cell):
    with pytest.raises(InvalidProgram):
        parse_program(cell)


def test_cell_size_limit():
    assert parse_program("[]" + " " * (MAX_CELL_BYTES - 2)) == []
    with pytest.raises(InvalidProgram, match="octets"):
        parse_program("[]" + " " * (MAX_CELL_BYTES - 1))


# --- soumission complète ---

TWO = {"a": puzzle(), "b": puzzle(targets=[3])}
GOOD = [["+", 0, 1, 2]]


def test_submission_round_trip(tmp_path):
    path = tmp_path / "s.csv"
    write_submission(path, {"b": [], "a": GOOD})
    assert score_submission(TWO, path) == {"a": 1, "b": 0}


@pytest.mark.parametrize(
    "text,reason",
    [
        ("", "en-tête"),
        ("id,prog\na,[]\n", "en-tête"),
        ("id,program\nb,[]\n", "manquant"),
        ("id,program\nb,[]\nb,[]\n", "double"),
        ("id,program\nz,[]\n", "inconnu"),
        ("id,program\nb,[],x\n", "colonne"),
        ("id,program\na,[]\nb,[]\n", "cible"),
    ],
)
def test_rejected_submissions(tmp_path, text, reason):
    path = tmp_path / "s.csv"
    path.write_text(text, encoding="utf-8")
    with pytest.raises(InvalidSubmission, match=reason):
        score_submission(TWO, path)


@pytest.mark.skipif(
    not (DATA / "sample_submission.csv").exists(), reason="données Kaggle absentes"
)
def test_sample_submission_score():
    scores = score_submission(load_puzzles(DATA / "puzzles.csv"), DATA / "sample_submission.csv")
    assert len(scores) == 1000
    assert sum(scores.values()) == 1_490_379
    assert max(scores.values()) == 2873
