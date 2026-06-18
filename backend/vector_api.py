from fastapi import APIRouter, HTTPException
from pydantic import BaseModel
from typing import List, Optional
import struct

from backend.embedding_client import embedding_client
from backend.vector_preprocessor import encode_vector_floats
from backend.vector_db_bridge import bridge

router = APIRouter(prefix="/api/vector", tags=["vector"])


class EmbedRequest(BaseModel):
    texts: List[str]
    provider: Optional[str] = None
    model: Optional[str] = None


class EmbedResponse(BaseModel):
    embeddings: List[List[float]]
    dim: int
    model: str


@router.post("/embed", response_model=EmbedResponse)
def embed_texts(req: EmbedRequest):
    try:
        results = embedding_client.embed(req.texts)
        dim = len(results[0]) if results else 0
        return EmbedResponse(embeddings=results, dim=dim, model=embedding_client.model)
    except Exception as e:
        raise HTTPException(status_code=500, detail=str(e))


class VectorInsertRequest(BaseModel):
    database: str
    table: str
    rows: List[dict]
    text_column: str = "content"
    vector_column: str = "embedding"


@router.post("/insert")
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
                    vals.append(f"'{v}'")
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
    index_name: Optional[str] = None
    limit: int = 10
    ef_search: int = 50
    select_columns: Optional[List[str]] = None


@router.post("/search")
def vector_search(req: VectorSearchRequest):
    try:
        query_emb = embedding_client.embed_single(req.text)
        if not query_emb:
            raise HTTPException(status_code=500, detail="Failed to generate embedding")
        encoded, dim = encode_vector_floats(query_emb)
        cols = ", ".join(req.select_columns) if req.select_columns else "*"
        sql = f"use {req.database}; select {cols} from {req.table} order by {req.vector_column} <-> {encoded} limit {req.limit};"
        result = bridge.execute(sql, database=req.database)
        return result
    except Exception as e:
        raise HTTPException(status_code=500, detail=str(e))


class CreateVectorTableRequest(BaseModel):
    database: str
    table: str
    columns: List[dict]
    vector_column: str = "embedding"


@router.post("/create-table")
def create_vector_table(req: CreateVectorTableRequest):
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
