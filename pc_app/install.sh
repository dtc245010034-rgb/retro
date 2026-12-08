#!/bin/sh
# Cai Retro: tao .venv, cai goi (requirements.txt), them loi tat vao menu ung dung. Chay lai nhieu lan van an toan.
set -e
DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$DIR"
if [ ! -x .venv/bin/pip ]; then
  rm -rf .venv
  python3 -m venv .venv || { echo "Không tạo được môi trường ảo. Thử: sudo apt install python3-venv" >&2; rm -rf .venv; exit 1; }
fi
.venv/bin/pip install -q -r requirements.txt
APPS="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
mkdir -p "$APPS"
F="$APPS/retro.desktop"
.venv/bin/python -m retro.autostart launcher > "$F.tmp"
mv "$F.tmp" "$F"
echo "Đã cài xong. Lối tắt: $F"
