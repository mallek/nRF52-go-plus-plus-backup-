#!/usr/bin/env bash
# Renders the real PokeGachi drawing code on the PC: one PPM per still, and one
# folder of frames per animated preview (gif_<name>/, with frames.txt).
#
#   bash tests/preview/render.sh <Adafruit_GFX library dir> <out dir> [pack file [1.47 pack file]]
#
# The pack file defaults to tests/packs/standin.pgpk. It is the active pack for the whole
# preview, except the 1.47 set (t147_*: every 1.47 screen at 172x320 with the safe margin
# drawn), which uses the 1.47 pack file when one is given (a critters pack, for example). The care 99 stills use tests/packs/solo.pgpk and the 255 creature stills use
# tests/packs/limit.pgpk, always from this repo, whatever pack file is given.
#
# Run this part in WSL (g++ is there). WSL python has no Pillow, so the PNG and
# GIF step runs separately with a python that has Pillow (for example the Windows
# one); it writes <name>.png per still, <name>.gif and a <name>_sheet.png of
# sampled frames per animated preview:
#   python -I tests/preview/ppm_to_png.py <out dir>
#
# Write the output outside tracked files (for example into build/preview, which git
# ignores) and never commit it.
set -euo pipefail

if [[ $# -lt 2 || $# -gt 4 ]]; then
  echo "usage: render.sh <Adafruit_GFX library dir> <out dir> [pack file [1.47 pack file]]" >&2
  exit 2
fi
GFX="$1"
OUT="$2"
HERE="$(cd "$(dirname "$0")" && pwd)"
PACK="${3:-$HERE/../packs/standin.pgpk}"
SOLO="$HERE/../packs/solo.pgpk"
LIMIT="$HERE/../packs/limit.pgpk"
TALL=("${@:4}")
SK="$HERE/../../code/nrf_emulator/pgpemu_xiao"
mkdir -p "$OUT"
OBJ="$OUT/obj"
mkdir -p "$OBJ"
# Frames from an earlier run would otherwise linger next to the new ones.
rm -rf "$OUT"/gif_*

DEFS="-DARDUINO=100 -DARDUINO_NRF52840_CLUE"
INC="-I$HERE/stub -I$GFX -I$SK -I$HERE/../support"

# The library is compiled quietly; our own units keep the strict flags.
g++ -std=c++17 -w $DEFS $INC -c "$GFX/Adafruit_GFX.cpp" -o "$OBJ/Adafruit_GFX.o"

g++ -std=c++17 -Wall -Wextra -Werror $DEFS $INC \
  "$HERE/preview_main.cpp" \
  "$OBJ/Adafruit_GFX.o" \
  "$SK/pp_menu_draw.cpp" \
  "$SK/pp_menu_logic.cpp" \
  "$SK/pp_menu_items.cpp" \
  "$SK/pp_status_draw.cpp" \
  "$HERE/menu_stubs.cpp" \
  "$SK/pp_gachi_sprites.cpp" \
  "$SK/pp_gachi_standin.cpp" \
  "$SK/pp_gachi_pack.cpp" \
  "$HERE/../support/pack_file.cpp" \
  "$SK/pp_gachi_ui.cpp" \
  "$SK/pp_home_condition.cpp" \
  "$SK/pp_gachi_layout.cpp" \
  "$SK/pp_home_focus.cpp" \
  "$SK/pp_battery_logic.cpp" \
  "$SK/pp_gachi_stage.cpp" \
  "$SK/pp_stage_marks.cpp" \
  "$SK/pp_gachi_stage_draw.cpp"   "$SK/pp_gachi_locations.cpp" \
  "$SK/pp_gachi_text.cpp" \
  "$SK/pp_gachi_logic.cpp" \
  "$SK/pp_gachi_battle.cpp" \
  -o "$OUT/preview"

"$OUT/preview" "$OUT" "$PACK" "$SOLO" "$LIMIT" "${TALL[@]}"
echo "wrote PPM files and frame folders to $OUT"
