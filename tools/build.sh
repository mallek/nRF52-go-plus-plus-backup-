#!/bin/sh
# Compile the firmware for one board.
#
# Usage: bash tools/build.sh <clue|xiao|xiao147> [--uf2]
#   clue     Adafruit CLUE
#   xiao     bare Seeed XIAO nRF52840 Plus (no extra board flags)
#   xiao147  XIAO Plus with the 1.47" touch display
# Output goes to build/<target>/ at the repo root. With --uf2 a .uf2 is made
# next to the .hex (family 0xADA52840). Needs arduino-cli with the matching core.
set -e

usage() {
  echo "usage: bash tools/build.sh <clue|xiao|xiao147> [--uf2]" >&2
  exit 1
}

[ $# -ge 1 ] || usage
TARGET="$1"
shift
MAKE_UF2=0
for arg in "$@"; do
  if [ "$arg" = "--uf2" ]; then
    MAKE_UF2=1
  else
    usage
  fi
done

HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/.." && pwd)
SKETCH="$ROOT/code/nrf_emulator/pgpemu_xiao"
OUT="$ROOT/build/$TARGET"

FLAGS=""
case "$TARGET" in
  clue)
    FQBN="adafruit:nrf52:cluenrf52840"
    VENDOR="adafruit"
    ;;
  xiao)
    FQBN="Seeeduino:nrf52:xiaonRF52840Plus"
    VENDOR="Seeeduino"
    ;;
  xiao147)
    FQBN="Seeeduino:nrf52:xiaonRF52840Plus"
    VENDOR="Seeeduino"
    FLAGS="-DPP_BOARD_XIAO147 -DCONFIG_NFCT_PINS_AS_GPIOS"
    ;;
  *)
    usage
    ;;
esac

if [ ! -f "$SKETCH/pp_identities.generated.h" ]; then
  echo "pp_identities.generated.h is missing in the sketch folder." >&2
  echo "Make it with the identity generator in tools/ (see the README)." >&2
  exit 1
fi
if [ ! -f "$SKETCH/pp_gachi_packs.generated.h" ]; then
  echo "pp_gachi_packs.generated.h is missing in the sketch folder." >&2
  echo "Make it with the pack builder in tools/packs/ (see the README)." >&2
  exit 1
fi

mkdir -p "$OUT"
# The log lives next to the build folder, not in it: arduino-cli clears the
# build path while it starts, which deleted a log opened inside it.
LOG="$ROOT/build/$TARGET.compile.log"
STATUS_FILE="$ROOT/build/$TARGET.compile.status"
rm -f "$LOG" "$STATUS_FILE"
# Keep arduino-cli's exit status across the tee (sh has no pipefail).
{ arduino-cli compile --fqbn "$FQBN" --build-path "$OUT" \
    --build-property "compiler.c.extra_flags=$FLAGS" \
    --build-property "compiler.cpp.extra_flags=$FLAGS" \
    "$SKETCH" 2>&1; echo $? > "$STATUS_FILE"; } | tee "$LOG"
BUILD_STATUS=$(cat "$STATUS_FILE")
rm -f "$STATUS_FILE"
if [ "$BUILD_STATUS" != "0" ]; then
  echo "arduino-cli compile failed (exit $BUILD_STATUS)" >&2
  exit 1
fi

if [ "$MAKE_UF2" = "1" ]; then
  DATA=$(arduino-cli config get directories.data)
  UF2CONV=$(ls "$DATA"/packages/$VENDOR/hardware/nrf52/*/tools/uf2conv/uf2conv.py 2>/dev/null | tail -1)
  if [ -z "$UF2CONV" ]; then
    UF2CONV=$(ls "$DATA"/packages/$VENDOR/hardware/nrf52/*/tools/uf2conv.py 2>/dev/null | tail -1)
  fi
  if [ -z "$UF2CONV" ]; then
    echo "uf2conv.py not found for $VENDOR under $DATA" >&2
    exit 1
  fi
  # Pick an interpreter that really runs: on Windows python3 can be the Store
  # stub, which exists on PATH but only prints "Python was not found".
  if python3 -c "" >/dev/null 2>&1; then
    PY="python3"
  elif python -c "" >/dev/null 2>&1; then
    PY="python"
  elif py -3 -c "" >/dev/null 2>&1; then
    PY="py -3"
  else
    echo "No working Python found (tried python3, python, py -3); needed for --uf2." >&2
    exit 1
  fi
  $PY "$UF2CONV" -f 0xADA52840 -c -o "$OUT/pgpemu_xiao.uf2" "$OUT/pgpemu_xiao.ino.hex"
  echo "UF2: $OUT/pgpemu_xiao.uf2"
fi

echo "== $TARGET =="
grep -E "^(Sketch uses|Global variables)" "$LOG" || true
