"""MiniSQL subprocess bridge (one-shot -q mode, reliable for HTTP)."""
from __future__ import annotations

import os
import subprocess
import time
from pathlib import Path
from typing import Any

from backend.parsers.table_output import parse_table_output


class MinisqlBridge:
    def __init__(self, minisql_bin: str | None = None, workdir: str | None = None):
        root = Path(__file__).resolve().parent.parent
        self.workdir = Path(workdir or root)
        self.bin = Path(
            minisql_bin
            or os.environ.get("MINISQL_BIN", self.workdir / "build" / "bin" / "main")
        )

    def start(self) -> None:
        if not self.bin.exists():
            raise FileNotFoundError(
                f"minisql binary not found: {self.bin}. "
                "On VM: cd ~/minisql/build && make -j && export MINISQL_BIN=~/minisql/build/bin/main"
            )

    def stop(self) -> None:
        pass

    def execute(self, sql: str, database: str | None = None) -> dict[str, Any]:
        self.start()
        args = [str(self.bin), "-q"]
        if database:
            args.append(f"use {database};")
        s = sql.strip()
        if not s.endswith(";"):
            s += ";"
        args.append(s)

        t0 = time.perf_counter()
        proc = subprocess.run(
            args,
            cwd=str(self.workdir),
            capture_output=True,
            text=True,
            timeout=120,
        )
        wall_ms = (time.perf_counter() - t0) * 1000
        raw = (proc.stdout or "") + (proc.stderr or "")
        parsed = parse_table_output(raw)
        metrics = parsed.get("metrics") or {}
        elapsed = metrics.get("elapsed_ms") or round(wall_ms, 3)
        plan = metrics.get("plan", "")
        ok = proc.returncode == 0 and "Error Encountered" not in raw
        scan_hint = ""
        if plan == "IndexScan":
            scan_hint = "B+ 树索引扫描（IndexScan）"
        elif plan == "SeqScan":
            scan_hint = "全表顺序扫描（SeqScan）"
        return {
            "ok": ok,
            "raw_stdout": raw,
            "columns": parsed.get("columns", []),
            "rows": parsed.get("rows", []),
            "message": parsed.get("message", ""),
            "row_count": parsed.get("row_count", 0),
            "elapsed_ms": elapsed,
            "plan": plan,
            "scan_hint": scan_hint,
            "metrics": {
                "plan": plan,
                "elapsed_ms": elapsed,
                "rows": parsed.get("row_count", 0),
                "lsn": metrics.get("lsn"),
                "buffer_pool_size": 20480,
                "replacer": "CLOCK",
                "exclusive_tablespace": True,
                "index_roots_page_id": 1,
            },
        }

    def execute_file(self, path: Path, database: str | None = None) -> dict[str, Any]:
        return self.execute(f'execfile "{path.as_posix()}";', database=database)


bridge = MinisqlBridge()
