"""Scan ./databases for catalog tree without extra C++ APIs."""
from pathlib import Path
from typing import Dict


def scan_catalog(databases_dir: Path) -> dict:
    if not databases_dir.exists():
        return {"databases": []}

    dbs = {}  # type: Dict[str, dict]
    for p in sorted(databases_dir.iterdir()):
        name = p.name
        if name.startswith("."):
            continue
        if name.endswith(".heap"):
            # school.users.heap -> db=school, table=users
            base = name[:-5]
            if "." in base:
                db_name, table_name = base.split(".", 1)
                dbs.setdefault(db_name, {"name": db_name, "tables": {}, "heap_files": []})
                dbs[db_name]["tables"].setdefault(table_name, {"name": table_name, "storage": "exclusive_heap"})
                dbs[db_name]["heap_files"].append(name)
            continue
        if "." in name:
            continue
        # Main DB file
        dbs.setdefault(name, {"name": name, "tables": {}, "heap_files": []})

    result = []
    for db_name, info in sorted(dbs.items()):
        tables = [
            {
                "name": t,
                "storage": meta.get("storage", "exclusive_heap"),
                "label": f"{t} (.heap 独占)",
            }
            for t, meta in sorted(info["tables"].items())
        ]
        result.append(
            {
                "name": db_name,
                "path": str(databases_dir / db_name),
                "tables": tables,
                "heap_files": info.get("heap_files", []),
            }
        )
    return {"databases": result, "index_roots_page_id": 1, "replacer": "CLOCK"}
