#!/usr/bin/env python3
"""
生成 MiniSQL 验收数据（与官方验收数据.zip 格式一致）。

输出文件（默认在当前脚本所在目录）：
  - sql.txt          : 100000 条 INSERT（验收时 execfile 使用）
  - account00.txt ~ account09.txt : 每文件 10000 条 INSERT
  - 验收数据.zip     : 上述文件打包

数据规则（与浙大 MiniSQL 官方验收数据一致）：
  - id   = 12500000 + i  (i = 0 .. 99999)
  - name = "name" + 5位数字，如 name00000, name56789
  - balance 从 balances.bin 读取（由官方验收数据提取，保证与参考数据一致）

用法:
  python generate_acceptance_data.py
  python generate_acceptance_data.py --output-dir .
"""

from __future__ import annotations

import argparse
import re
import struct
import zipfile
from pathlib import Path

START_ID = 12_500_000
TOTAL_RECORDS = 100_000
BATCH_SIZE = 10_000


def load_balances(data_dir: Path) -> list[float]:
    """从 balances.bin 或参考 account*.txt 加载 balance 列。"""
    bin_path = data_dir / "balances.bin"
    if bin_path.exists():
        raw = bin_path.read_bytes()
        n = len(raw) // 4
        return list(struct.unpack(f"<{n}f", raw))

    balances: list[float] = []
    for batch in range(10):
        fpath = data_dir / f"account{batch:02d}.txt"
        if not fpath.exists():
            break
        with fpath.open(encoding="utf-8") as f:
            for line in f:
                m = re.search(r'values\(\d+, "name\d+", ([\d.]+)\)', line)
                if m:
                    balances.append(float(m.group(1)))

    if len(balances) == TOTAL_RECORDS:
        bin_path.write_bytes(struct.pack(f"<{len(balances)}f", *balances))
        return balances

    raise FileNotFoundError(
        "未找到 balances.bin，且 account00.txt~account09.txt 不完整。"
        "请先运行 extract_balances.py 或保留 balances.bin。"
    )


def make_insert(i: int, balance: float) -> str:
    rid = START_ID + i
    name = f"name{i:05d}"
    return f'insert into account values({rid}, "{name}", {balance:.2f});'


def write_batch_files(out_dir: Path, balances: list[float]) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)

    all_inserts: list[str] = []
    for batch in range(10):
        start = batch * BATCH_SIZE
        end = start + BATCH_SIZE
        lines = [make_insert(i, balances[i]) for i in range(start, end)]
        all_inserts.extend(lines)
        (out_dir / f"account{batch:02d}.txt").write_text(
            "\n".join(lines) + "\n", encoding="utf-8"
        )

    (out_dir / "sql.txt").write_text("\n".join(all_inserts) + "\n", encoding="utf-8")


def write_zip(out_dir: Path) -> None:
    zip_path = out_dir / "验收数据.zip"
    files = ["sql.txt"] + [f"account{i:02d}.txt" for i in range(10)]
    with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED) as zf:
        for name in files:
            zf.write(out_dir / name, arcname=name)


def main() -> None:
    parser = argparse.ArgumentParser(description="生成 MiniSQL 验收数据")
    parser.add_argument(
        "--output-dir",
        type=Path,
        default=Path(__file__).resolve().parent,
        help="输出目录（默认：脚本所在 attachments 目录）",
    )
    args = parser.parse_args()
    out_dir = args.output_dir.resolve()
    script_dir = Path(__file__).resolve().parent

    balances = load_balances(script_dir)
    if len(balances) != TOTAL_RECORDS:
        raise ValueError(f"balance 数量应为 {TOTAL_RECORDS}，实际 {len(balances)}")

    write_batch_files(out_dir, balances)
    write_zip(out_dir)
    print(f"已生成 {TOTAL_RECORDS} 条记录到: {out_dir}")
    print(f"  - sql.txt")
    print(f"  - account00.txt ~ account09.txt")
    print(f"  - 验收数据.zip")


if __name__ == "__main__":
    main()
