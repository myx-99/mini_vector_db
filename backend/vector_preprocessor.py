"""
SQL pre-processor for VECTOR type support.
Converts VECTOR syntax to CHAR-encoded format understood by the existing parser.
Also handles vector literal encoding/decoding.

Encoding format for VECTOR(n):
  CHAR column with length = 4 + n*4 bytes
  [dim: 4B uint32 LE][float_0: 4B]...[float_n-1: 4B]
"""

import re
import struct
import json

# Regex to match VECTOR(n) type definition
VECTOR_TYPE_RE = re.compile(r"\bVECTOR\s*\(\s*(\d+)\s*\)", re.IGNORECASE)

# Regex to match vector literal [f1, f2, f3, ...]
VECTOR_LITERAL_RE = re.compile(r"\[([\d.eE+\-\s,]+)\]")


def encode_vector_floats(floats, dim=None):
    """Encode a list of floats into a CHAR-compatible bytes string.
    Returns (escaped_string, dim).
    """
    dim = dim or len(floats)
    floats = list(floats)[:dim]
    while len(floats) < dim:
        floats.append(0.0)
    data = struct.pack("<I", dim) + struct.pack(f"<{dim}f", *floats)
    return escape_bytes_for_sql(data), dim


def escape_bytes_for_sql(data):
    """Escape binary data for SQL string literal (hex encoding)."""
    return "X'" + data.hex() + "'"


def parse_vector_literal(literal_str):
    """Parse a vector literal string like '[0.1, 0.2, 0.3]' into list of floats."""
    parts = literal_str.strip("[]").split(",")
    return [float(p.strip()) for p in parts if p.strip()]


def decode_vector_bytes(data):
    """Decode binary CHAR data back to list of floats.
    data can be bytes or hex string.
    """
    if isinstance(data, str):
        data = bytes.fromhex(data.replace("X'", "").replace("'", ""))
    if len(data) < 4:
        return []
    dim = struct.unpack("<I", data[:4])[0]
    floats = struct.unpack(f"<{dim}f", data[4:4 + dim * 4])
    return list(floats)


def preprocess_sql(sql: str, table_schemas: dict = None) -> tuple:
    """Pre-process SQL to handle VECTOR syntax.

    Args:
        sql: Original SQL string
        table_schemas: {table_name: {col_name: {"type": "vector", "dim": 128}}}

    Returns:
        (processed_sql, vector_column_map)
        vector_column_map: {table_name: {col_name: dim}}
    """
    vector_col_map = {}

    # 1. Handle CREATE TABLE: VECTOR(n) -> CHAR(n*4+4)
    create_match = re.match(
        r"(?i)create\s+table\s+(\w+)\s*\((.+)\)\s*;?\s*$",
        sql, re.DOTALL
    )
    if create_match:
        table_name = create_match.group(1)
        columns_def = create_match.group(2)
        col_map = {}

        def replace_vector_type(m):
            dim = int(m.group(1))
            char_len = 4 + dim * 4
            return f"char({char_len})"

        new_columns = VECTOR_TYPE_RE.sub(replace_vector_type, columns_def)

        # Track which columns are vectors
        for col_def in re.finditer(
            r"(\w+)\s+vector\s*\(\s*(\d+)\s*\)",
            columns_def, re.IGNORECASE
        ):
            col_name = col_def.group(1).lower()
            dim = int(col_def.group(2))
            col_map[col_name] = dim

        if col_map:
            vector_col_map[table_name] = col_map

        new_sql = f"create table {table_name} ({new_columns});"
        return new_sql, vector_col_map

    # 2. Handle INSERT: convert vector literals to hex-encoded CHAR
    insert_match = re.match(
        r"(?i)insert\s+into\s+(\w+)\s+values\s*\((.+)\)\s*;?\s*$",
        sql, re.DOTALL
    )
    if insert_match:
        table_name = insert_match.group(1).lower()
        values_str = insert_match.group(2)
        col_map = (table_schemas or {}).get(table_name, {})

        def replace_vector_literal(m):
            inner = m.group(1)
            floats = parse_vector_literal("[" + inner + "]")
            dim = None
            for vcol, vdim in col_map.items():
                dim = vdim
                break
            encoded, _ = encode_vector_floats(floats, dim or len(floats))
            return encoded

        new_values = VECTOR_LITERAL_RE.sub(replace_vector_literal, values_str)
        new_sql = f"insert into {insert_match.group(1)} values ({new_values});"
        return new_sql, vector_col_map

    return sql, vector_col_map


def extract_vector_schemas(show_tables_output: str) -> dict:
    """Track vector column schemas from table metadata.
    This should be populated from a separate schema registry.
    """
    return {}
