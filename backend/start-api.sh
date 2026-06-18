#!/usr/bin/env bash
# 在 VM 项目根目录运行: bash backend/start-api.sh
set -e
cd "$(dirname "$0")/.."
export VDB_BIN="${VDB_BIN:-$PWD/build/bin/main}"
if [[ ! -x "$VDB_BIN" ]]; then
  echo "错误: 找不到 $VDB_BIN ，请先 cd build && make -j"
  exit 1
fi
pip3 install -r backend/requirements.txt -q
echo "Mini Vector DB API: http://0.0.0.0:8000"
echo "健康检查: curl http://127.0.0.1:8000/api/health"
echo "二进制: $VDB_BIN"
exec python3 -m uvicorn backend.main:app --host 0.0.0.0 --port 8000
