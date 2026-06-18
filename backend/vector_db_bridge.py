"""Vector DB subprocess bridge (one-shot -q mode, reliable for HTTP)."""
import os
import subprocess
import time
from pathlib import Path
from typing import Any, Dict, List, Optional

from backend.parsers.table_output import parse_btree_json, parse_table_output


class VectorDBBridge:
    def __init__(self, vdb_bin: Optional[str] = None, workdir: Optional[str] = None):
        root = Path(__file__).resolve().parent.parent
        self.workdir = Path(workdir or root)
        self.bin = Path(
            vdb_bin
            or os.environ.get("VDB_BIN", self.workdir / "build" / "bin" / "main")
        )

    def start(self) -> None:
        if not self.bin.exists():
            raise FileNotFoundError(
                f"vector db binary not found: {self.bin}. "
                "On VM: cd ~/mini_vector_db/build && make -j && export VDB_BIN=~/mini_vector_db/build/bin/main"
            )

    def stop(self) -> None:
        pass

    def execute(self, sql: str, database: Optional[str] = None, timeout_sec: int = 120) -> Dict[str, Any]:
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
            timeout=timeout_sec,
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
                "fetch": metrics.get("fetch"),
                "hit": metrics.get("hit"),
                "bpm_used": metrics.get("bpm_used"),
                "explain": metrics.get("explain", False),
            },
        }

    def dump_btree(self, table: str, index: Optional[str] = None, database: Optional[str] = None) -> Dict[str, Any]:
        sql = f"dump btree {table} {index};" if index else f"dump btree {table};"
        result = self.execute(sql, database=database)
        tree = parse_btree_json(result.get("raw_stdout", ""))
        result["btree"] = tree
        return result

    def explain(self, sql: str, database: Optional[str] = None) -> Dict[str, Any]:
        inner = sql.strip()
        if inner.lower().startswith("explain "):
            inner = inner[8:].strip()
        return self.execute(f"explain {inner}", database=database)

    @staticmethod
    def _parse_script_lines(script: str, database: Optional[str] = None) -> List[str]:
        lines: List[str] = []
        if database:
            lines.append(f"use {database};")
        for raw in script.splitlines():
            s = raw.strip()
            if not s or s.startswith("--"):
                continue
            if not s.endswith(";"):
                s += ";"
            lines.append(s)
        return lines

    @staticmethod
    def _result_from_proc(proc: subprocess.CompletedProcess, wall_ms: float) -> Dict[str, Any]:
        raw = (proc.stdout or "") + (proc.stderr or "")
        parsed = parse_table_output(raw)
        metrics = parsed.get("metrics") or {}
        elapsed = metrics.get("elapsed_ms") or round(wall_ms, 3)
        plan = metrics.get("plan", "")
        lowered = raw.lower()
        ok = proc.returncode == 0
        ok = ok and "sql execute error" not in lowered
        ok = ok and "syntax error" not in lowered
        ok = ok and "no file" not in lowered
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
                "fetch": metrics.get("fetch"),
                "hit": metrics.get("hit"),
                "bpm_used": metrics.get("bpm_used"),
                "explain": metrics.get("explain", False),
            },
        }

    def execute_script(self, script: str, database: Optional[str] = None, timeout_sec: int = 600) -> Dict[str, Any]:
        """Run many statements in one engine process via ``main --batch`` (stdin)."""
        self.start()
        lines = self._parse_script_lines(script, database=database)
        if not lines:
            return {"ok": False, "message": "脚本为空", "raw_stdout": "", "columns": [], "rows": []}

        t0 = time.perf_counter()
        proc = subprocess.run(
            [str(self.bin), "--batch"],
            input="\n".join(lines) + "\n",
            cwd=str(self.workdir),
            capture_output=True,
            text=True,
            timeout=timeout_sec,
        )
        wall_ms = (time.perf_counter() - t0) * 1000
        out = self._result_from_proc(proc, wall_ms)
        out["statements"] = len(lines)
        out["elapsed_ms"] = round(wall_ms, 3)
        return out

    def execute_file(self, path: Path, database: Optional[str] = None) -> Dict[str, Any]:
        script = path.read_text(encoding="utf-8", errors="replace")
        return self.execute_script(script, database=database)


bridge = VectorDBBridge()
