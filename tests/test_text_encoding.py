"""Text files must be opened as UTF-8 by name.

Without an encoding, Python uses the PC's own language settings, and setup then
fails on Japanese, Chinese and Korean Windows.
"""

import ast
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[1]
SOURCES = sorted([*(ROOT / "ebtools").rglob("*.py"), *(ROOT / "tools" / "setup_tool").rglob("*.py")])


def _opens_without_encoding(source: str) -> list[int]:
    lines = []
    for node in ast.walk(ast.parse(source)):
        if not isinstance(node, ast.Call):
            continue
        func = node.func
        is_builtin = isinstance(func, ast.Name) and func.id == "open"
        if not is_builtin and not (
            isinstance(func, ast.Attribute) and func.attr in ("open", "read_text", "write_text")
        ):
            continue
        if isinstance(func, ast.Attribute) and isinstance(func.value, ast.Name) and func.value.id == "Image":
            continue  # PIL
        mode_index = 1 if is_builtin else 0
        name = "open" if is_builtin else func.attr
        modes = [k.value for k in node.keywords if k.arg == "mode"] + node.args[mode_index : mode_index + 1]
        binary = name == "open" and any(isinstance(m, ast.Constant) and "b" in str(m.value) for m in modes)
        if not binary and not any(k.arg == "encoding" for k in node.keywords):
            lines.append(node.lineno)
    return lines


@pytest.mark.parametrize("path", SOURCES, ids=lambda p: p.relative_to(ROOT).as_posix())
def test_text_files_name_their_encoding(path):
    assert _opens_without_encoding(path.read_text(encoding="utf-8")) == []
