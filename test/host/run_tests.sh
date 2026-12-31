#!/bin/sh
# Compila y ejecuta los tests de host. Compilador: $CXX, o el primero que
# encuentre entre g++, clang++ y "python -m ziglang c++".
# UBSan solo si el compilador lo trae (MinGW en Windows no lo tiene).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT="$HERE/../.."
OUT="${TMPDIR:-/tmp}/asistente_host_tests"
if [ -z "$CXX" ]; then
  for c in g++ clang++; do command -v $c >/dev/null 2>&1 && CXX=$c && break; done
fi
[ -z "$CXX" ] && CXX="python -m ziglang c++"
SAN="-fsanitize=undefined -fno-sanitize-recover=all"
printf 'int main(){return 0;}\n' > "$OUT.probe.cpp"
# shellcheck disable=SC2086
$CXX $SAN -o "$OUT.probe" "$OUT.probe.cpp" >/dev/null 2>&1 || SAN=""
rm -f "$OUT.probe" "$OUT.probe.exe" "$OUT.probe.cpp"
SRCS="$HERE/test_main.cpp $HERE/test_q8_chat.cpp $HERE/test_comandos.cpp \
      $ROOT/src/llm/Llama.cpp $ROOT/src/llm/LlamaQ8.cpp $ROOT/src/llm/ChatSession.cpp \
      $ROOT/src/chat/Utf8Text.cpp $ROOT/src/chat/ChatLog.cpp $ROOT/src/ui/KeyboardLayout.cpp \
      $ROOT/src/storage/PrefsData.cpp $ROOT/src/display/Theme.cpp $ROOT/src/rutinas/Rutina.cpp \
      $ROOT/src/equipos/Borrador.cpp $ROOT/src/web/Sesiones.cpp $ROOT/src/app/Historial.cpp       $ROOT/src/ota/Paquete.cpp $ROOT/command_engine.cpp"
for perfil in 1 0; do
  echo "== CON_LLM=$perfil"
  # shellcheck disable=SC2086
  $CXX -std=c++17 -O2 -Wall -Wextra -Werror -DHOST_TEST -DCON_LLM=$perfil -I"$HERE/shim" $SAN -o "$OUT" $SRCS -lm
  "$OUT" "$HERE/fixtures"
done
