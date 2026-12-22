#!/bin/sh
# Host checks for ACNH Power Pockets (no devkitPro needed).
#  1. Unit tests of the UI model (source/pp_model.cpp).
#  2. Syntax check of every source file against minimal libnx / SDL2 stubs,
#     with the same language flags as the Switch build (gnu++17, no exceptions, no RTTI).
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="${PP_TMP:-${TMPDIR:-/tmp}}/pp_host_build"
mkdir -p "$OUT"
CXX="${CXX:-clang++}"
FLAGS="-std=gnu++17 -fno-exceptions -fno-rtti -Wall -Wextra -Wno-unused-parameter"

echo "== unit tests (pp_model) =="
$CXX $FLAGS -O1 -g -fsanitize=address,undefined \
    "$ROOT/source/pp_model.cpp" "$ROOT/tests/host/test_model.cpp" -o "$OUT/test_model"
# Reference glyph mapping from the design tool (needs Python Pillow); skipped without it.
if python3 -c "import PIL" 2>/dev/null && python3 "$ROOT/tools/make_item_glyphs.py" --dump "$OUT/glyph_dump.txt"; then
    export PP_ROOT="$ROOT" PP_GLYPH_DUMP="$OUT/glyph_dump.txt"
fi
PP_TMP="$OUT" PP_ASSETS="$ROOT/assets" "$OUT/test_model"

echo
echo "== unit tests (pp_update) =="
$CXX $FLAGS -O1 -g -fsanitize=address,undefined \
    "$ROOT/source/pp_update.cpp" "$ROOT/tests/host/test_update.cpp" -lz -o "$OUT/test_update"
PP_TMP="$OUT" PP_ROOT="$ROOT" "$OUT/test_update"

echo
echo "== unit tests (pp_lists, pp_receive) =="
$CXX $FLAGS -O1 -g -fsanitize=address,undefined \
    "$ROOT/source/pp_model.cpp" "$ROOT/source/pp_lists.cpp" "$ROOT/tests/host/test_lists.cpp" -o "$OUT/test_lists"
PP_TMP="$OUT" PP_ASSETS="$ROOT/assets" "$OUT/test_lists"
$CXX $FLAGS -O1 -g -fsanitize=address,undefined \
    "$ROOT/source/pp_receive.cpp" "$ROOT/tests/host/test_receive.cpp" -o "$OUT/test_receive"
"$OUT/test_receive"

echo
echo "== unit tests (pp_designs) =="
$CXX $FLAGS -O1 -g -fsanitize=address,undefined \
    "$ROOT/source/pp_designs.cpp" "$ROOT/tests/host/test_designs.cpp" -o "$OUT/test_designs"
"$OUT/test_designs"

echo
echo "== syntax check against libnx / SDL2 stubs =="
for f in "$ROOT"/source/*.cpp; do
    echo "  $(basename "$f")"
    $CXX $FLAGS -fsyntax-only -D__SWITCH__ -DAPP_VERSION_STR='"host"' \
        -I"$ROOT/tests/host/stubs" -I"$ROOT/source" "$f"
done
echo "OK"
