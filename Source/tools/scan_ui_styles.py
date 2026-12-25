#!/usr/bin/env python3
"""Read-only scanner for UI style migration debt (v7.3.0+)."""
from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
PATTERNS = {
    "setStyleSheet": re.compile(r"setStyleSheet\s*\("),
    "BDiagPattern": re.compile(r"Qt::BDiagPattern"),
    "FluentLabel": re.compile(r"Fluent\s+(Light|Dark)", re.IGNORECASE),
    "ConsolasFont": re.compile(r'QFont\s*\(\s*(?:QStringLiteral\s*\()?"Consolas"'),
    "HexColor": re.compile(r"#[0-9a-fA-F]{6}\b"),
}
EXCLUDES = {
    "setStyleSheet": {"apptheme.cpp", "comparewindow_events.cpp"},
    "BDiagPattern": {"apptheme.cpp"},
}


def scan() -> int:
    targets = sorted(
        list((ROOT / "ui").rglob("*.cpp"))
        + list((ROOT / "ui").rglob("*.h"))
        + list((ROOT / "compare_app").glob("*.qml"))
    )
    totals: dict[str, int] = {k: 0 for k in PATTERNS}
    per_pattern: dict[str, list[tuple[str, int]]] = {k: [] for k in PATTERNS}

    for path in targets:
        text = path.read_text(encoding="utf-8", errors="replace")
        rel = path.relative_to(ROOT).as_posix()
        for key, regex in PATTERNS.items():
            if path.name in EXCLUDES.get(key, set()):
                continue
            count = len(regex.findall(text))
            if count:
                totals[key] += count
                per_pattern[key].append((rel, count))

    for key in PATTERNS:
        print(f"=== {key}: {totals[key]} ===")
        for rel, count in per_pattern[key]:
            print(f"  {rel}: {count}")
    return 0


if __name__ == "__main__":
    sys.exit(scan())
