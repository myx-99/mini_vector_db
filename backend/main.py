"""
MiniSQL Web API — run on Ubuntu VM inside project root:
  pip install -r backend/requirements.txt
  export MINISQL_BIN=~/minisql/build/bin/main
  uvicorn backend.main:app --host 0.0.0.0 --port 8000
"""
import os
import subprocess
import tempfile
from pathlib import Path
from typing import Optional

from fastapi import FastAPI, File, HTTPException, UploadFile
from fastapi.middleware.cors import CORSMiddleware
from pydantic import BaseModel

from backend.catalog_scan import scan_catalog
from backend.minisql_bridge import bridge

ROOT = Path(__file__).resolve().parent.parent
DATABASES_DIR = ROOT / "databases"

app = FastAPI(title="MiniSQL Console API", version="1.0.0")
app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_credentials=True,
    allow_methods=["*"],
    allow_headers=["*"],
)


class SqlRequest(BaseModel):
    sql: str
    database: Optional[str] = None


@app.on_event("startup")
def startup() -> None:
    DATABASES_DIR.mkdir(exist_ok=True)
    (ROOT / "tmp").mkdir(exist_ok=True)
    try:
        bridge.start()
    except FileNotFoundError:
        pass


@app.on_event("shutdown")
def shutdown() -> None:
    bridge.stop()


@app.get("/api/health")
def health():
    bin_path = str(bridge.bin)
    return {
        "ok": True,
        "minisql_bin": bin_path,
        "bin_exists": Path(bin_path).exists(),
        "workdir": str(bridge.workdir),
    }


@app.get("/api/catalog")
def get_catalog():
    return scan_catalog(DATABASES_DIR)


@app.get("/api/metrics/config")
def metrics_config():
    return {
        "buffer_pool_size": 20480,
        "page_size": 4096,
        "replacer": "CLOCK",
        "exclusive_tablespace": True,
        "separated_internal_page": True,
        "index_roots_page_id": 1,
    }


@app.post("/api/sql/execute")
def execute_sql(req: SqlRequest):
    try:
        return bridge.execute(req.sql, database=req.database)
    except FileNotFoundError as e:
        raise HTTPException(503, str(e)) from e
    except Exception as e:
        raise HTTPException(500, str(e)) from e


@app.post("/api/sql/execfile")
async def execfile_sql(database: Optional[str] = None, file: UploadFile = File(...)):
    if not database:
        raise HTTPException(400, "请先在请求参数中指定 database=school")
    try:
        raw = await file.read()
        script = raw.decode("utf-8", errors="replace")
        return bridge.execute_script(script, database=database, timeout_sec=600)
    except FileNotFoundError as e:
        raise HTTPException(503, str(e)) from e
    except subprocess.TimeoutExpired as e:
        raise HTTPException(
            504,
            "脚本执行超时（>10分钟）。请改用 scripts/demo-btree-medium.sql 或在 VM 上 --batch 执行。",
        ) from e
    except Exception as e:
        raise HTTPException(500, str(e)) from e


@app.post("/api/sql/restart")
def restart_bridge():
    bridge.stop()
    bridge.start()
    return {"ok": True}


@app.post("/api/sql/explain")
def explain_sql(req: SqlRequest):
    try:
        return bridge.explain(req.sql, database=req.database)
    except FileNotFoundError as e:
        raise HTTPException(503, str(e)) from e


@app.get("/api/index/btree")
def get_btree(database: str, table: str, index: Optional[str] = None):
    try:
        return bridge.dump_btree(table, index=index, database=database)
    except FileNotFoundError as e:
        raise HTTPException(503, str(e)) from e
