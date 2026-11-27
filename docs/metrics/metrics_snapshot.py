"""Render the generated metrics snapshot from two Git refs."""

from __future__ import annotations

import io
import subprocess
import tarfile
import tempfile
from pathlib import Path

from metrics_omen import omen_summary
from metrics_sources import (
    CATEGORIES,
    OmenSummary,
    category_of,
    category_totals,
    line_count,
    role_of,
    source_files,
)

ROOT = Path(__file__).resolve().parents[2]


def extract_ref(ref: str, destination: Path) -> None:
    archive = subprocess.run(
        ["git", "-C", str(ROOT), "archive", ref],
        check=True,
        capture_output=True,
    ).stdout
    with tarfile.open(fileobj=io.BytesIO(archive), mode="r:") as package:
        package.extractall(destination, filter="data")


def header(base_ref: str, target_ref: str) -> list[str]:
    return [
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


def line_inventory(
    base_totals: dict[str, dict[str, int]],
    target_totals: dict[str, dict[str, int]],
) -> list[str]:
    output = []
    for category in CATEGORIES:
        base = base_totals[category]
        target = target_totals[category]
        output.append(
            f"| {category} | {base['files']} | {base['lines']} | "
            f"{target['files']} | {target['lines']} | "
            f"{target['files'] - base['files']:+d} | "
            f"{target['lines'] - base['lines']:+d} |"
        )
    return output


def delta_row(name: str, base: int, target: int) -> str:
    return f"| {name} | {base} | {target} | {target - base:+d} |"


def complexity_inventory(base: OmenSummary, target: OmenSummary) -> list[str]:
    return [
        "",
        "## Function complexity",
        "",
        "| metric | base | target | delta |",
        "| --- | ---: | ---: | ---: |",
        delta_row("functions", base.functions, target.functions),
        delta_row("total cyclomatic", base.cyclomatic, target.cyclomatic),
        delta_row("maximum cyclomatic", base.max_cyclomatic, target.max_cyclomatic),
        delta_row("maximum function lines", base.max_lines, target.max_lines),
        delta_row("threshold violations", base.violations, target.violations),
    ]


def file_inventory(root: Path, files: list[Path]) -> list[str]:
    output = [
        "",
        "## Target file inventory",
        "",
        "| file | category | lines | responsibility |",
        "| --- | --- | ---: | --- |",
    ]
    for relative in files:
        output.append(
            f"| `{relative.as_posix()}` | {category_of(relative)} | "
            f"{line_count(root, relative)} | {role_of(relative)} |"
        )
    return output


def render_snapshot(
    base_ref: str,
    target_ref: str,
    base_root: Path,
    target_root: Path,
) -> list[str]:
    base_totals = category_totals(base_root)
    target_totals = category_totals(target_root)
    base_omen = omen_summary(base_root)
    target_omen = omen_summary(target_root)
    files = source_files(target_root)
    return [
        *header(base_ref, target_ref),
        *line_inventory(base_totals, target_totals),
        *complexity_inventory(base_omen, target_omen),
        *file_inventory(target_root, files),
    ]


def extracted_roots(
    base_ref: str, target_ref: str, temporary_root: Path
) -> tuple[Path, Path]:
    base_root = temporary_root / "base"
    target_root = temporary_root / "target"
    base_root.mkdir()
    target_root.mkdir()
    extract_ref(base_ref, base_root)
    extract_ref(target_ref, target_root)
    return base_root, target_root


def snapshot(base_ref: str, target_ref: str, destination: Path) -> None:
    with tempfile.TemporaryDirectory(prefix="svg-editor-metrics-") as temporary:
        roots = extracted_roots(base_ref, target_ref, Path(temporary))
        output = render_snapshot(base_ref, target_ref, *roots)
        destination.write_text("\n".join(output) + "\n", encoding="utf-8")
