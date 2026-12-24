"""Vérificateur local : applique les règles de notes/competition.md.

Le score est le nombre total d'instructions. Un seul programme invalide fait
rejeter toute la soumission, donc `score_submission` lève une erreur dans ce cas.
"""

from __future__ import annotations

import csv
import json
import sys
from collections.abc import Sequence
from dataclasses import dataclass
from pathlib import Path

MAX_INSTRUCTIONS = 4096
MAX_CELL_BYTES = 128 * 1024
OPS = ("+", "-", "*", "/")


class InvalidProgram(ValueError):
    """Le programme enfreint une règle."""


class InvalidSubmission(ValueError):
    """La soumission serait rejetée."""


@dataclass(frozen=True)
class Puzzle:
    id: str
    starting_values: tuple[int, ...]
    targets: tuple[int, ...]
    value_limit: int
    registers: int = 48


def _is_int(x: object) -> bool:
    return isinstance(x, int) and not isinstance(x, bool)


def parse_program(cell: str) -> list:
    """Décode une cellule `program` en contrôlant sa taille."""
    size = len(cell.encode("utf-8"))
    if size > MAX_CELL_BYTES:
        raise InvalidProgram(f"cellule de {size} octets (max {MAX_CELL_BYTES})")
    try:
        program = json.loads(cell)
    except (ValueError, RecursionError) as e:
        raise InvalidProgram(f"JSON illisible : {e}") from e
    if not isinstance(program, list):
        raise InvalidProgram("le programme doit être un tableau JSON")
    return program


def verify_program(puzzle: Puzzle, program: Sequence) -> int:
    """Exécute le programme et renvoie son nombre d'instructions."""
    if len(program) > MAX_INSTRUCTIONS:
        raise InvalidProgram(f"{len(program)} instructions (max {MAX_INSTRUCTIONS})")
    regs: list[int | None] = [None] * puzzle.registers
    regs[: len(puzzle.starting_values)] = puzzle.starting_values
    missing = set(puzzle.targets) - set(puzzle.starting_values)

    for n, instruction in enumerate(program):

        def fail(reason: str, n=n, instruction=instruction):
            raise InvalidProgram(f"instruction {n} {instruction!r} : {reason}")

        if not isinstance(instruction, (list, tuple)) or len(instruction) != 4:
            fail("format attendu [op, i, j, d]")
        op, i, j, d = instruction
        if op not in OPS:
            fail("opération inconnue")
        if not all(_is_int(r) and 0 <= r < puzzle.registers for r in (i, j, d)):
            fail("registre invalide")
        a, b = regs[i], regs[j]
        if a is None or b is None:
            fail("lecture d'un registre indéfini")
        if op == "+":
            result = a + b
        elif op == "*":
            result = a * b
        elif op == "-":
            if a <= b:
                fail(f"soustraction non positive ({a} - {b})")
            result = a - b
        else:
            result, rest = divmod(a, b)
            if rest:
                fail(f"division non exacte ({a} / {b})")
        if result > puzzle.value_limit:
            fail(f"{result} dépasse value_limit={puzzle.value_limit}")
        regs[d] = result
        missing.discard(result)

    if missing:
        raise InvalidProgram(f"{len(missing)} cible(s) absente(s), dont {min(missing)}")
    return len(program)


def load_puzzles(path: str | Path) -> dict[str, Puzzle]:
    with open(path, newline="", encoding="utf-8") as f:
        return {
            row["id"]: Puzzle(
                row["id"],
                tuple(json.loads(row["starting_values"])),
                tuple(json.loads(row["targets"])),
                int(row["value_limit"]),
                int(row["registers"]),
            )
            for row in csv.DictReader(f)
        }


def score_submission(puzzles: dict[str, Puzzle], path: str | Path) -> dict[str, int]:
    """Renvoie {id: nombre d'instructions}. Lève InvalidSubmission à la moindre faute."""
    csv.field_size_limit(sys.maxsize)
    scores: dict[str, int] = {}
    errors: list[str] = []
    with open(path, newline="", encoding="utf-8") as f:
        reader = csv.reader(f)
        header = next(reader, None)
        if header != ["id", "program"]:
            raise InvalidSubmission(f"en-tête {header!r}, attendu id,program")
        for row in reader:
            if len(row) != 2:
                errors.append(f"ligne {reader.line_num} : {len(row)} colonne(s) au lieu de 2")
                continue
            pid, cell = row
            if pid not in puzzles:
                errors.append(f"{pid} : identifiant inconnu")
            elif pid in scores:
                errors.append(f"{pid} : identifiant en double")
            else:
                scores[pid] = 0
                try:
                    scores[pid] = verify_program(puzzles[pid], parse_program(cell))
                except InvalidProgram as e:
                    errors.append(f"{pid} : {e}")
    absent = [pid for pid in puzzles if pid not in scores]
    if absent:
        errors.append(f"{len(absent)} identifiant(s) manquant(s), dont {absent[0]}")
    if errors:
        shown = "\n  ".join(errors[:10])
        raise InvalidSubmission(f"{len(errors)} erreur(s) :\n  {shown}")
    return scores


def read_programs(path: str | Path) -> dict[str, list]:
    """Lit {id: programme} sans vérifier les programmes."""
    csv.field_size_limit(sys.maxsize)
    with open(path, newline="", encoding="utf-8") as f:
        return {row["id"]: parse_program(row["program"]) for row in csv.DictReader(f)}


def write_submission(path: str | Path, programs: dict[str, list]) -> None:
    with open(path, "w", newline="", encoding="utf-8") as f:
        writer = csv.writer(f, lineterminator="\n")
        writer.writerow(["id", "program"])
        for pid, program in programs.items():
            writer.writerow([pid, json.dumps(program, separators=(",", ":"))])
