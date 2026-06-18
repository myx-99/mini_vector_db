#!/usr/bin/env python3
"""从参考 account*.txt 提取 balance 序列，保存为 balances.bin（仅需运行一次）。"""

import re
import struct
from pathlib import Path

TOTAL = 100_000
SCRIPT_DIR = Path(__file__).resolve().parent

# 优先使用同目录下已有的 account 文件；也可指向外部参考目录
REF_DIRS = [
    SCRIPT_DIR,
    Path(r"C:\Users\魏子安\AppData\Local\Temp\minisql-ref2\test file"),
]


def main() -> None:
    balances: list[float] = []
    for ref_dir in REF_DIRS:
        if not ref_dir.exists():
            continue
        balances.clear()
        for batch in range(10):
            fpath = ref_dir / f"account{batch:02d}.txt"
            if not fpath.exists():
                balances.clear()
                break
            with fpath.open(encoding="utf-8") as f:
                for line in f:
                    m = re.search(r'values\(\d+, "name\d+", ([\d.]+)\)', line)
                    if m:
                        balances.append(float(m.group(1)))
        if len(balances) == TOTAL:
            out = SCRIPT_DIR / "balances.bin"
            out.write_bytes(struct.pack(f"<{len(balances)}f", *balances))
            print(f"已保存 {len(balances)} 个 balance 到 {out}")
            return

    raise SystemExit("未找到完整的 account00.txt ~ account09.txt（共 100000 条 INSERT）")


if __name__ == "__main__":
    main()
