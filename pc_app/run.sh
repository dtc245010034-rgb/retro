#!/bin/sh
# Tao venv o pc_app/.venv (lan dau), cai thu vien, chay app.
set -e
cd "$(dirname "$0")"
[ -d .venv ] || python3 -m venv .venv
.venv/bin/pip install -q -r requirements.txt
exec .venv/bin/python -m retro "$@"
