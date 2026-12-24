"""Compile les solveurs C++ dans build/, seulement quand leur source a changé."""

from __future__ import annotations

import platform
import subprocess
from pathlib import Path

HERE = Path(__file__).parent
BUILD = Path(__file__).parents[2] / "build"


def compile_cpp(source: Path, standard: str = "c++17", compiler: str = "c++") -> Path:
    """Renvoie le binaire de `source`, optimisé pour le processeur courant."""
    binary = BUILD / source.stem
    if not binary.exists() or binary.stat().st_mtime < source.stat().st_mtime:
        BUILD.mkdir(exist_ok=True)
        native = "-mcpu=native" if platform.machine() in ("arm64", "aarch64") else "-march=native"
        subprocess.run(
            [compiler, f"-std={standard}", "-O3", native, "-pthread", str(source), "-o", str(binary)],
            check=True,
        )
    return binary


def compile_tool(name: str) -> Path:
    """Compile src/elfcalc/<name>.cpp."""
    return compile_cpp(HERE / f"{name}.cpp")
