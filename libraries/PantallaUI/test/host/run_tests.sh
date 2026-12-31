#!/bin/sh
# Compila y ejecuta los tests de host de PantallaUI. Compilador: $CXX, o el
# primero que encuentre entre g++ y clang++.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
SRC="$HERE/../../src"
OUT="${TMPDIR:-/tmp}/pantallaui_host_tests"
if [ -z "$CXX" ]; then
  for c in g++ clang++; do command -v $c >/dev/null 2>&1 && CXX=$c && break; done
fi
# shellcheck disable=SC2086
$CXX -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
     -o "$OUT" "$HERE/test_pui.cpp" "$SRC"/pui_*.cpp "$SRC"/gen/pui_*.cpp -lm 2>/dev/null \
  || $CXX -std=c++17 -O1 -g -Wall -Wextra -Werror -o "$OUT" "$HERE/test_pui.cpp" "$SRC"/pui_*.cpp "$SRC"/gen/pui_*.cpp -lm
"$OUT"
