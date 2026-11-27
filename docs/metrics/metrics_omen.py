"""Omen report normalization and aggregate complexity metrics."""

from __future__ import annotations

import json
import shutil
import subprocess
from functools import partial
from itertools import chain
from pathlib import Path
from typing import Any

from metrics_sources import OmenSummary, category_of


def run(command: list[str]) -> str:
    completed = subprocess.run(
        command,
        check=True,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    return completed.stdout


def omen_report(root: Path) -> dict[str, Any]:
    executable = shutil.which("omen")
    if executable is None:
        raise RuntimeError("omen was not found on PATH")
    output = run(
        [executable, "-f", "json", "-p", str(root), "complexity", "--top", "0"]
    )
    return json.loads(output)


def reported_path(root: Path, raw_path: str) -> Path:
    relative = Path(raw_path.replace("\\", "/"))
    return relative.relative_to(root) if relative.is_absolute() else relative


def report_entry(root: Path, entry: dict[str, Any]) -> tuple[Path, list[dict[str, Any]]]:
    return reported_path(root, entry["path"]), entry.get("functions", [])


def categorized_entry(entry: tuple[Path, list[dict[str, Any]]]) -> bool:
    return category_of(entry[0]) is not None


def categorized_entries(
    root: Path, report: dict[str, Any]
) -> filter[tuple[Path, list[dict[str, Any]]]]:
    entries = map(partial(report_entry, root), report.get("files", []))
    return filter(categorized_entry, entries)


def report_functions(
    root: Path, report: dict[str, Any]
) -> chain[dict[str, Any]]:
    groups = (functions for _, functions in categorized_entries(root, report))
    return chain.from_iterable(groups)


def metric_of(function: dict[str, Any], name: str) -> int:
    return int(function.get("metrics", {}).get(name, 0))


def cyclomatic_ok(function: dict[str, Any]) -> bool:
    return metric_of(function, "cyclomatic") < 4


def lines_ok(function: dict[str, Any]) -> bool:
    return metric_of(function, "lines") < 80


def function_compliant(function: dict[str, Any]) -> bool:
    return cyclomatic_ok(function) and lines_ok(function)


def omen_summary(root: Path) -> OmenSummary:
    functions = list(report_functions(root, omen_report(root)))
    cyclomatic = [metric_of(function, "cyclomatic") for function in functions]
    lines = [metric_of(function, "lines") for function in functions]
    return OmenSummary(
        functions=len(functions),
        cyclomatic=sum(cyclomatic),
        max_cyclomatic=max(cyclomatic, default=0),
        max_lines=max(lines, default=0),
        violations=sum(not function_compliant(function) for function in functions),
    )
