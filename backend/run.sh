#!/usr/bin/env bash
# Run from project root on Ubuntu VM
set -e
cd "$(dirname "$0")/.."
export MINISQL_BIN="${MINISQL_BIN:-$(pwd)/build/bin/main}"
pip3 install -r backend/requirements.txt -q
exec python3 -m uvicorn backend.main:app --host 0.0.0.0 --port 8000 --reload
