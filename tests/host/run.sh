#!/usr/bin/env bash
# Chay cac test host cho firmware/retro (g++ -std=c++17, -Wall -Wextra -Werror: canh bao la loi).
set -euo pipefail
cd "$(dirname "$0")/../.."
OUT="${TMPDIR:-/tmp}/retro_host_tests"
mkdir -p "$OUT"
for t in tests/host/test_*.cpp; do
  name="$(basename "$t" .cpp)"
  # lien ket moi nguon trong src (model.cpp can text.cpp)
  g++ -std=c++17 -Wall -Wextra -Werror -Ifirmware/retro/src "$t" firmware/retro/src/*.cpp -o "$OUT/$name"
  "$OUT/$name"
done
echo "TAT CA TEST DAT"
