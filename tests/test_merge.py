from elfcalc.merge import merge, read_origins, write_origins
from elfcalc.verifier import Puzzle, write_submission

P = {i: Puzzle(i, (3, 6), (9,), 100) for i in "abc"}
SHORT = [["+", 0, 1, 2]]
LONG = [["+", 0, 0, 2], ["+", 0, 1, 2]]


def test_keeps_shortest_valid_and_its_origin(tmp_path):
    x, y = tmp_path / "x.csv", tmp_path / "y.csv"
    write_submission(x, {"a": LONG, "b": SHORT, "c": LONG})
    write_submission(y, {"a": SHORT, "b": SHORT, "c": []})  # c est invalide chez y
    write_origins(y, {"a": "autrui"})
    programs, origins = merge(P, [("nous", x), ("public", y)])
    assert programs == {"a": SHORT, "b": SHORT, "c": LONG}
    assert origins == {"a": "autrui", "b": "nous", "c": "nous"}


def test_origins_round_trip(tmp_path):
    write_origins(tmp_path / "s.csv", {"a": "x, y"})
    assert read_origins(tmp_path / "s.csv") == {"a": "x, y"}
    assert read_origins(tmp_path / "absent.csv") == {}
