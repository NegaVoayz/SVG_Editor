"""Production source inventory and categorization for generated metrics."""

from __future__ import annotations

from dataclasses import dataclass
from functools import partial
from pathlib import Path

SOURCE_SUFFIXES = {".cc", ".hh"}
EXCLUDED_PARTS = {"tests", "build"}
CATEGORIES = ("core", "assembly", "plugin")
ASSEMBLY_SOURCES = {
    "Ui/src/Session.cc",
    "Ui/src/Session.hh",
    "Ui/src/main.cc",
}
EXACT_CATEGORIES = {
    source: "assembly" for source in ASSEMBLY_SOURCES
}
TOP_LEVEL_CATEGORIES = {
    "Model": "core",
    "Protocol": "core",
    "Editor": "core",
    "Planner": "core",
    "FileSystem": "core",
    "Ir": "core",
    "Interpreter": "core",
    "Ui": "core",
    "Operation": "core",
    "Plugin": "assembly",
    "Plugins": "plugin",
}
ROLES = {
    "Model": "SVG tree, history, storage and model values",
    "Protocol": "closed backend intents, events, views and refusals",
    "Editor": "staged tree edits and typed field writes",
    "Planner": "backend intent routing and display state",
    "FileSystem": "SVG/XML syntax, paths and directory adapter",
    "Ir": "closed frontend operations, data, flows and results",
    "Interpreter": "commands, projection and IR-to-Intent translation",
    "Ui": "text syntax, rendering and command tables",
    "Operation": "legacy operation-facing compatibility code",
    "Plugin": "plugin ABI, discovery, manifests, configuration and publication",
    "Plugins/Basic": "ordinary SVG shape descriptors, creates and handlers",
    "Plugins/Box": "box type, command, projector and property handler",
    "Plugins/Match": "match type, command, projector and property handler",
    "Plugins/Star": "global dirty-star brief decorator",
    "Plugins/Stats": "read-only stats command",
    "Plugins/Directory": "directory command and filesystem intent",
}


@dataclass
class OmenSummary:
    functions: int = 0
    cyclomatic: int = 0
    max_cyclomatic: int = 0
    max_lines: int = 0
    violations: int = 0


def category_of(relative: Path) -> str | None:
    if EXCLUDED_PARTS.intersection(relative.parts):
        return None
    top = next(iter(relative.parts), "")
    exact = EXACT_CATEGORIES.get(relative.as_posix())
    return exact if exact is not None else TOP_LEVEL_CATEGORIES.get(top)


def role_of(relative: Path) -> str:
    text = relative.as_posix()
    if text in ASSEMBLY_SOURCES:
        return "CLI composition root and plugin assembly"
    matches = [
        (prefix, role)
        for prefix, role in ROLES.items()
        if text.startswith(prefix + "/")
    ]
    if not matches:
        return "unclassified production source"
    return max(matches, key=lambda item: len(item[0]))[1]


def has_source_suffix(path: Path) -> bool:
    return path.is_file() and path.suffix in SOURCE_SUFFIXES


def relative_path(root: Path, path: Path) -> Path:
    return path.relative_to(root)


def source_files(root: Path) -> list[Path]:
    candidates = filter(has_source_suffix, root.rglob("*"))
    relatives = map(partial(relative_path, root), candidates)
    return sorted(filter(category_of, relatives))


def line_count(root: Path, relative: Path) -> int:
    text = (root / relative).read_text(encoding="utf-8", errors="replace")
    return len(text.splitlines())


def category_totals(root: Path) -> dict[str, dict[str, int]]:
    totals = {category: {"files": 0, "lines": 0} for category in CATEGORIES}
    for relative in source_files(root):
        category = category_of(relative)
        totals[category]["files"] += 1
        totals[category]["lines"] += line_count(root, relative)
    return totals
