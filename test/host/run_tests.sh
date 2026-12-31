#!/bin/sh
# Compila y ejecuta los tests de host. Compilador: $CXX, o el primero que
# encuentre entre g++, clang++ y "python -m ziglang c++".
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT="$HERE/../.."
OUT="${TMPDIR:-/tmp}/llmchat_host_tests"
if [ -z "$CXX" ]; then
  for c in g++ clang++; do command -v $c >/dev/null 2>&1 && CXX=$c && break; done
fi
[ -z "$CXX" ] && CXX="python -m ziglang c++"
SRCS="$HERE/test_main.cpp $HERE/test_q8_chat.cpp $ROOT/src/llm/Llama.cpp $ROOT/src/llm/LlamaQ8.cpp $ROOT/src/llm/ChatSession.cpp $ROOT/src/chat/Utf8Text.cpp $ROOT/src/chat/ChatLog.cpp \
      $ROOT/src/ui/KeyboardLayout.cpp $ROOT/src/storage/PrefsData.cpp $ROOT/src/display/Theme.cpp $ROOT/src/rutinas/Rutina.cpp $ROOT/src/equipos/Borrador.cpp"
# shellcheck disable=SC2086
$CXX -std=c++17 -O2 -Wall -Wextra -Werror -DHOST_TEST -fsanitize=undefined \
     -fno-sanitize-recover=all -o "$OUT" $SRCS -lm
"$OUT" "$HERE/fixtures"
