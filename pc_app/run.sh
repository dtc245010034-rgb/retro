#!/bin/sh
# Tao venv o pc_app/.venv (lan dau), cai thu vien, chay app.
set -e
cd "$(dirname "$0")"
if [ ! -x .venv/bin/pip ]; then
  rm -rf .venv
  python3 -m venv .venv || { echo "Không tạo được môi trường ảo. Thử: sudo apt install python3-venv" >&2; rm -rf .venv; exit 1; }
fi
.venv/bin/pip install -q -r requirements.txt
exec .venv/bin/python -m retro "$@"
