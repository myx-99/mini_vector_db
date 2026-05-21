"""Parse MiniSQL ASCII table output into structured data."""
from __future__ import annotations

import re
from typing import Any

METRICS_RE = re.compile(
    r"@@MINISQL\s+plan=(\w+)\s+ms=(\d+)\s+rows=(\d+)\s+lsn=(\d+)\s*@@"
)
INFO_RE = re.compile(r"^\[INFO\].*$", re.MULTILINE)


def parse_metrics(text: str) -> dict[str, Any] | None:
    m = METRICS_RE.search(text)
    if not m:
        return None
    return {
        "plan": m.group(1),
        "elapsed_ms": int(m.group(2)),
        "rows": int(m.group(3)),
        "lsn": int(m.group(4)),
    }


def strip_noise(text: str) -> str:
    lines = []
    for line in text.splitlines():
        if line.startswith("[INFO]"):
            continue
        if "@@MINISQL" in line:
            continue
        lines.append(line)
    return "\n".join(lines)


def parse_table_output(text: str) -> dict[str, Any]:
    """Parse bordered table (+---+ / | col |) or status lines."""
    clean = strip_noise(text)
    metrics = parse_metrics(text)
    lines = [ln.rstrip() for ln in clean.splitlines() if ln.strip()]

    if not lines:
        return {
            "columns": [],
            "rows": [],
            "message": "",
            "metrics": metrics,
            "row_count": metrics["rows"] if metrics else 0,
        }

    # Status-only results
    joined = "\n".join(lines)
    if not any(ln.startswith("+") for ln in lines):
        msg = joined.strip()
        row_count = 0
        m = re.search(r"(\d+)\s+row", msg)
        if m:
            row_count = int(m.group(1))
        if metrics and metrics.get("rows"):
            row_count = metrics["rows"]
        return {
            "columns": [],
            "rows": [],
            "message": msg,
            "metrics": metrics,
            "row_count": row_count,
        }

    # Find header row between divider lines
    dividers = [i for i, ln in enumerate(lines) if ln.startswith("+")]
    if len(dividers) < 2:
        return {
            "columns": [],
            "rows": [],
            "message": joined,
            "metrics": metrics,
            "row_count": 0,
        }

    header_idx = dividers[0] + 1
    if header_idx >= len(lines) or not lines[header_idx].startswith("|"):
        return {
            "columns": [],
            "rows": [],
            "message": joined,
            "metrics": metrics,
            "row_count": 0,
        }

    def split_row(row_line: str) -> list[str]:
        parts = [p.strip() for p in row_line.strip("|").split("|")]
        return parts

    columns = split_row(lines[header_idx])
    data_rows: list[list[str]] = []
    for ln in lines[header_idx + 2 :]:
        if ln.startswith("+"):
            break
        if ln.startswith("|"):
            data_rows.append(split_row(ln))

    row_count = len(data_rows)
    if metrics and metrics.get("rows") is not None:
        row_count = metrics["rows"]

    return {
        "columns": columns,
        "rows": data_rows,
        "message": "",
        "metrics": metrics,
        "row_count": row_count,
    }
