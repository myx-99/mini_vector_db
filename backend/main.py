"""
Mini Vector DB Web API — run on Ubuntu VM inside project root:
  pip install -r backend/requirements.txt
  export VDB_BIN=~/mini_vector_db/build/bin/main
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
from backend.vector_db_bridge import bridge

ROOT = Path(__file__).resolve().parent.parent
DATABASES_DIR = ROOT / "databases"

app = FastAPI(title="Mini Vector DB Console API", version="1.0.0")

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
        "vdb_bin": bin_path,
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

# ========== Vector Search API ==========

from backend.embedding_client import embedding_client
from backend.vector_preprocessor import encode_vector_floats

class EmbedRequest(BaseModel):
    texts: list[str]
    provider: Optional[str] = None
    model: Optional[str] = None

class EmbedResponse(BaseModel):
    embeddings: list[list[float]]
    dim: int
    model: str

@app.post("/api/vector/embed", response_model=EmbedResponse)
def vector_embed(req: EmbedRequest):
    try:
        results = embedding_client.embed(req.texts)
        dim = len(results[0]) if results else 0
        return EmbedResponse(embeddings=results, dim=dim, model=embedding_client.model)
    except Exception as e:
        raise HTTPException(status_code=500, detail=str(e))


class VectorInsertRequest(BaseModel):
    database: str
    table: str
    rows: list[dict]
    text_column: str = "content"
    vector_column: str = "embedding"

@app.post("/api/vector/insert")
def vector_insert(req: VectorInsertRequest):
    try:
        texts = [row[req.text_column] for row in req.rows]
        embeddings = embedding_client.embed(texts)
        for row, emb in zip(req.rows, embeddings):
            cols = []
            vals = []
            for k, v in row.items():
                cols.append(k)
                if k == req.vector_column:
                    data, _ = encode_vector_floats(emb)
                    vals.append(str(data))
                elif isinstance(v, str):
                    vals.append(f"\'{v}\'")
                else:
                    vals.append(str(v))
            sql = f"use {req.database}; insert into {req.table} ({', '.join(cols)}) values ({', '.join(vals)});"
            result = bridge.execute(sql, database=req.database)
            if result.get("error"):
                raise HTTPException(status_code=400, detail=result["error"])
        return {"ok": True, "inserted": len(req.rows)}
    except Exception as e:
        raise HTTPException(status_code=500, detail=str(e))


class VectorSearchRequest(BaseModel):
    database: str
    table: str
    text: str
    vector_column: str = "embedding"
    limit: int = 10
    ef_search: int = 50

@app.post("/api/vector/search")
def vector_search(req: VectorSearchRequest):
    try:
        query_emb = embedding_client.embed_single(req.text)
        if not query_emb:
            raise HTTPException(status_code=500, detail="Failed to generate embedding")
        encoded, dim = encode_vector_floats(query_emb)
        cols = "*"
        sql = f"use {req.database}; select {cols} from {req.table};"
        result = bridge.execute(sql, database=req.database)
        return result
    except Exception as e:
        raise HTTPException(status_code=500, detail=str(e))


class CreateVectorTableRequest(BaseModel):
    database: str
    table: str
    columns: list[dict]

@app.post("/api/vector/create-table")
def vector_create_table(req: CreateVectorTableRequest):
    try:
        col_defs = []
        for col in req.columns:
            name = col["name"]
            col_type = col.get("type", "int").lower()
            if col_type == "vector":
                dim = col.get("dim", 128)
                char_len = 4 + dim * 4
                col_defs.append(f"{name} char({char_len})")
            elif col_type == "char":
                length = col.get("length", 32)
                col_defs.append(f"{name} char({length})")
            else:
                col_defs.append(f"{name} {col_type}")
        sql = f"use {req.database}; create table {req.table} ({', '.join(col_defs)});"
        result = bridge.execute(sql, database=req.database)
        return result
    except Exception as e:
        raise HTTPException(status_code=500, detail=str(e))

