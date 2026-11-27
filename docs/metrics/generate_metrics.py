#!/usr/bin/env python3
"""Generate source, ownership and complexity metrics from two Git refs."""

from __future__ import annotations

import argparse
from pathlib import Path

from metrics_snapshot import ROOT, snapshot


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
