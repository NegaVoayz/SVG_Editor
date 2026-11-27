#!/usr/bin/env python3
"""Generate source, ownership and complexity metrics from two Git refs."""

from __future__ import annotations

import argparse
import io
import json
import shutil
import subprocess
import tarfile
import tempfile
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCE_SUFFIXES = {".cc", ".hh"}
ASSEMBLY_SOURCES = {
    "Ui/src/Session.cc",
    "Ui/src/Session.hh",
    "Ui/src/main.cc",
}
CORE_DIRECTORIES = {
    "Model",
    "Protocol",
    "Editor",
    "Planner",
    "FileSystem",
    "Ir",
    "Interpreter",
    "Ui",
    "Operation",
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


def extract_ref(ref: str, destination: Path) -> None:
    archive = subprocess.run(
        ["git", "-C", str(ROOT), "archive", ref],
        check=True,
        capture_output=True,
    ).stdout
    with tarfile.open(fileobj=io.BytesIO(archive), mode="r:") as package:
        package.extractall(destination, filter="data")


def category_of(relative: Path) -> str | None:
    if "tests" in relative.parts or "build" in relative.parts:
        return None
    if relative.as_posix() in ASSEMBLY_SOURCES:
        return "assembly"
    top = relative.parts[0] if relative.parts else ""
    if top == "Plugins":
        return "plugin"
    if top == "Plugin":
        return "assembly"
    if top in CORE_DIRECTORIES:
        return "core"
    return None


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


def source_files(root: Path) -> list[Path]:
    result = []
    for path in root.rglob("*"):
        if not path.is_file() or path.suffix not in SOURCE_SUFFIXES:
            continue
        relative = path.relative_to(root)
        if category_of(relative) is not None:
            result.append(relative)
    return sorted(result)


def line_count(root: Path, relative: Path) -> int:
    text = (root / relative).read_text(encoding="utf-8", errors="replace")
    return len(text.splitlines())


def omen_summary(root: Path) -> OmenSummary:
    executable = shutil.which("omen")
    if executable is None:
        raise RuntimeError("omen was not found on PATH")
    output = run(
        [executable, "-f", "json", "-p", str(root), "complexity", "--top", "0"]
    )
    report = json.loads(output)
    summary = OmenSummary()
    for file_entry in report.get("files", []):
        relative = Path(file_entry["path"].replace("\\", "/"))
        if relative.is_absolute():
            relative = relative.relative_to(root)
        if category_of(relative) is None:
            continue
        for function in file_entry.get("functions", []):
            metrics = function.get("metrics", {})
            cyclomatic = int(metrics.get("cyclomatic", 0))
            lines = int(metrics.get("lines", 0))
            summary.functions += 1
            summary.cyclomatic += cyclomatic
            summary.max_cyclomatic = max(summary.max_cyclomatic, cyclomatic)
            summary.max_lines = max(summary.max_lines, lines)
            if cyclomatic >= 4 or lines >= 80:
                summary.violations += 1
    return summary


def category_totals(root: Path) -> dict[str, dict[str, int]]:
    totals = {
        "core": {"files": 0, "lines": 0},
        "assembly": {"files": 0, "lines": 0},
        "plugin": {"files": 0, "lines": 0},
    }
    for relative in source_files(root):
        category = category_of(relative)
        if category is None:
            continue
        totals[category]["files"] += 1
        totals[category]["lines"] += line_count(root, relative)
    return totals


def snapshot(base_ref: str, target_ref: str, destination: Path) -> None:
    with tempfile.TemporaryDirectory(prefix="svg-editor-metrics-") as temporary:
        temporary_root = Path(temporary)
        base_root = temporary_root / "base"
        target_root = temporary_root / "target"
        base_root.mkdir()
        target_root.mkdir()
        extract_ref(base_ref, base_root)
        extract_ref(target_ref, target_root)

        base_totals = category_totals(base_root)
        target_totals = category_totals(target_root)
        base_omen = omen_summary(base_root)
        target_omen = omen_summary(target_root)
        files = source_files(target_root)

        output = [
            "# Generated Metrics",
            "",
            f"Base ref: `{base_ref}`. Target ref: `{target_ref}`.",
            "",
            "The script measures production `.cc` and `.hh` files from Git archives.",
            "Tests, build output, dependencies, Markdown and the Python generator are",
            "excluded. `assembly` is `Plugin/` plus the CLI composition root; `plugin`",
            "is `Plugins/`; `core` is the remaining C++ host modules.",
            "",
            "## Line inventory",
            "",
            "| category | base files | base lines | target files | target lines | file delta | line delta |",
            "| --- | ---: | ---: | ---: | ---: | ---: | ---: |",
        ]
        for category in ("core", "assembly", "plugin"):
            base = base_totals[category]
            target = target_totals[category]
            output.append(
                f"| {category} | {base['files']} | {base['lines']} | "
                f"{target['files']} | {target['lines']} | "
                f"{target['files'] - base['files']:+d} | "
                f"{target['lines'] - base['lines']:+d} |"
            )

        output.extend(
            [
                "",
                "## Function complexity",
                "",
                "| metric | base | target | delta |",
                "| --- | ---: | ---: | ---: |",
                f"| functions | {base_omen.functions} | {target_omen.functions} | "
                f"{target_omen.functions - base_omen.functions:+d} |",
                f"| total cyclomatic | {base_omen.cyclomatic} | "
                f"{target_omen.cyclomatic} | "
                f"{target_omen.cyclomatic - base_omen.cyclomatic:+d} |",
                f"| maximum cyclomatic | {base_omen.max_cyclomatic} | "
                f"{target_omen.max_cyclomatic} | "
                f"{target_omen.max_cyclomatic - base_omen.max_cyclomatic:+d} |",
                f"| maximum function lines | {base_omen.max_lines} | "
                f"{target_omen.max_lines} | "
                f"{target_omen.max_lines - base_omen.max_lines:+d} |",
                f"| threshold violations | {base_omen.violations} | "
                f"{target_omen.violations} | "
                f"{target_omen.violations - base_omen.violations:+d} |",
                "",
                "## Target file inventory",
                "",
                "| file | category | lines | responsibility |",
                "| --- | --- | ---: | --- |",
            ]
        )
        for relative in files:
            output.append(
                f"| `{relative.as_posix()}` | {category_of(relative)} | "
                f"{line_count(target_root, relative)} | {role_of(relative)} |"
            )
        destination.write_text("\n".join(output) + "\n", encoding="utf-8")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--base", default="final")
    parser.add_argument("--target", default="HEAD")
    parser.add_argument(
        "--output", type=Path, default=ROOT / "docs/metrics/snapshot.md"
    )
    arguments = parser.parse_args()
    snapshot(arguments.base, arguments.target, arguments.output)
    print(arguments.output)


if __name__ == "__main__":
    main()
