#!/usr/bin/env python3
"""Generate scripts/demo-btree-large.sql for multi-level B+ tree demo."""
from pathlib import Path

def write_demo(path: Path, n: int) -> None:
    lines = [
        "create table btree_demo (id int unique, payload int, primary key(id));",
    ]
    lines.extend(f"insert into btree_demo values ({i}, {i});" for i in range(1, n + 1))
    lines.append("select * from btree_demo where id = 1;")
    lines.append(f"select * from btree_demo where id = {n};")
    path.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    print(f"Wrote {path} ({len(lines)} lines)")


if __name__ == "__main__":
    root = Path(__file__).resolve().parent
    write_demo(root / "demo-btree-small.sql", 50)
    write_demo(root / "demo-btree-medium.sql", 380)
    write_demo(root / "demo-btree-large.sql", 600)
