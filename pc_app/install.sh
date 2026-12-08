#!/bin/sh
# Cai Retro: tao .venv, cai goi (requirements.txt), them loi tat vao menu ung dung. Chay lai nhieu lan van an toan.
set -e
DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$DIR"
[ -d .venv ] || python3 -m venv .venv
.venv/bin/pip install -q -r requirements.txt
APPS="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
mkdir -p "$APPS"
F="$APPS/retro.desktop"
{
  printf '[Desktop Entry]\nType=Application\nName=Retro\n'
  printf 'Comment=Dock thông báo Retro\n'
  printf 'Exec="%s/run.sh"\nPath=%s\nTerminal=false\nCategories=Utility;\n' "$DIR" "$DIR"
} > "$F.tmp"
mv "$F.tmp" "$F"
echo "Đã cài xong. Lối tắt: $F"
