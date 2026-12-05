#!/usr/bin/env bash
# Chay cac test host cho firmware/retro (g++ -std=c++17, khong canh bao).
set -euo pipefail
cd "$(dirname "$0")/../.."
OUT="${TMPDIR:-/tmp}/retro_host_tests"
mkdir -p "$OUT"
for t in tests/host/test_*.cpp; do
  name="$(basename "$t" .cpp)"
  src="firmware/retro/src/${name#test_}.cpp"
  g++ -std=c++17 -Wall -Wextra -Werror -Ifirmware/retro/src "$t" "$src" -o "$OUT/$name"
  "$OUT/$name"
done
echo "TAT CA TEST DAT"
