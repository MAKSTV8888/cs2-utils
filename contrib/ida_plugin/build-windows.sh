#!/usr/bin/env bash
# Кросс-сборка плагина под Windows x64 через zig.
#
# Зачем: проверить, что код компилируется и линкуется, не имея Windows.
# Это НЕ замена сборке в Visual Studio — итоговый .dll для себя собирай там.
#
# Требуется:
#   pip install ziglang==0.13.0
#   исходники SDK:  codeload.github.com/HexRaysSA/ida-sdk/tar.gz/refs/tags/v9.3.1-sdk.1
#
# Запуск:  IDASDK=/path/to/ida-sdk-9.3.1-sdk.1/src ./build-windows.sh
set -euo pipefail

: "${IDASDK:?не задан IDASDK — путь к папке src из архива SDK}"
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${OUT:-$HERE/build}"
ZIG="${ZIG:-zig}"

mkdir -p "$OUT"

CFLAGS=(-target x86_64-windows-gnu -std=c++17
        -D__NT__ -D__IDP__ -DCS2_BRIDGE_VERSION='"0.1.0"'
        -Wno-nullability-completeness -Wno-unknown-warning-option
        -I"$HERE/include" -I"$IDASDK/include")

for f in plugin bridge_server commands json_wire; do
    echo "== $f.cpp"
    "$ZIG" c++ "${CFLAGS[@]}" -c "$HERE/src/$f.cpp" -o "$OUT/$f.o"
done

echo "== линковка"
"$ZIG" c++ -target x86_64-windows-gnu -shared \
    -o "$OUT/cs2_bridge_9.dll" \
    "$OUT/plugin.o" "$OUT/bridge_server.o" "$OUT/commands.o" "$OUT/json_wire.o" \
    "$HERE/exports.def" \
    -L"$IDASDK/lib/x64_win_64" -lida -lws2_32

echo "готово: $OUT/cs2_bridge_9.dll"
