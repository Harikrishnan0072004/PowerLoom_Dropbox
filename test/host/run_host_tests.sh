#!/usr/bin/env bash
# Build and run the PC-side pick-math and design-record unit tests.
#
#   ./test/host/run_host_tests.sh                 plain build
#   ./test/host/run_host_tests.sh --asan          add address + UB sanitizers
#   DROPBOX_TEST_BOARD=esp32 ./test/host/run_host_tests.sh   re-test the 6000-pick cap
#   DROPBOX_TEST_VERBOSE=1 ./test/host/run_host_tests.sh     echo the sliced prints
#
# Exit code 0 = every case passed, 1 = at least one failed: safe to wire into CI.
set -euo pipefail

HOST_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# Suffix strip, not "$HOST_DIR/../..": bash resolves .. wrongly on
# //wsl.localhost UNC paths and escapes to the share root.
ROOT="${HOST_DIR%/test/host}"
CXX="${CXX:-g++}"
CC="${CC:-cc}"

if [ ! -f "$ROOT/dropbox.ino" ]; then
  echo "project root not found above $HOST_DIR" >&2
  exit 2
fi

# Run from the repo root with relative paths: MSYS mkdir cannot create a
# //wsl.localhost UNC directory, but the same tools accept relative paths.
cd "$ROOT"
OUT="build/host"

if command -v python3 >/dev/null 2>&1; then
  PY="$(command -v python3)"
elif command -v python >/dev/null 2>&1; then
  PY="$(command -v python)"
else
  echo "python is required to slice the sketch" >&2
  exit 2
fi

# The board selects MAX_PICKS_TOTAL (9999 on S3/RP2040, 6000 on classic ESP32),
# which is what the capacity cases are written against.
BOARD="${DROPBOX_TEST_BOARD:-esp32-s3}"
case "$BOARD" in
  esp32-s3) ARCH_FLAGS=(-DARDUINO_ARCH_ESP32 -DDROPBOX_BOARD_ESP32_S3) ;;
  esp32)    ARCH_FLAGS=(-DARDUINO_ARCH_ESP32) ;;
  rp2040)   ARCH_FLAGS=(-DARDUINO_ARCH_RP2040) ;;
  *)
    echo "DROPBOX_TEST_BOARD must be esp32-s3, esp32 or rp2040" >&2
    exit 2
    ;;
esac

mkdir -p "$OUT"

EXTRA=()
if [ "${1:-}" = "--asan" ]; then
  if printf 'int main(void){return 0;}' |
     "$CXX" -fsanitize=address,undefined -x c - -o "$OUT/_asan_probe" 2>/dev/null; then
    EXTRA+=(-fsanitize=address,undefined)
    rm -f "$OUT/_asan_probe"
  else
    echo "WARNING: $CXX has no sanitizer runtime here, running the plain build" >&2
  fi
fi

# Step 1: copy the real function bodies out of the sketch. This is also the
# drift alarm - it fails if a sliced function was renamed or reshaped, or if a
# harness global no longer matches dropbox_state.h.
"$PY" Tools/extract_sketch_logic.py --root "$ROOT" --out-dir "$OUT"

# Step 2: compile the slice against the harness stubs. The linker picks the
# name its platform expects (dropbox_pick_math_tests.exe on Windows), so clear
# both first - a stale Linux binary from the other shell otherwise gets run.
BIN="$OUT/dropbox_pick_math_tests"
rm -f "$BIN" "$BIN.exe"

"$CXX" -std=c++11 -Wall -Wextra -Wno-unused-parameter -g -O0 \
  "${ARCH_FLAGS[@]}" \
  -I include -I models -I "$OUT" -I test/host \
  "${EXTRA[@]+"${EXTRA[@]}"}" \
  test/host/dropbox_host_sketch.cpp \
  test/host/cases_pick_math.cpp \
  -o "$BIN"

# Step 3: run. The binary's exit code is the verdict.
echo
if [ -f "$BIN.exe" ]; then
  "$BIN.exe"
else
  "$BIN"
fi

# Test the persistent design-record codec and v8-only format.
RECORD_BIN="$OUT/dropbox_design_record_tests"
rm -f "$RECORD_BIN" "$RECORD_BIN.exe"
"$CC" -std=c99 -Wall -Wextra -g -O0 \
  "${ARCH_FLAGS[@]}" \
  -I include -I models -I test/host/stubs -I test/host \
  "${EXTRA[@]+"${EXTRA[@]}"}" \
  src/features/storage/design_record.c \
  test/host/cases_design_record.c \
  -o "$RECORD_BIN"

echo
if [ -f "$RECORD_BIN.exe" ]; then
  "$RECORD_BIN.exe"
else
  "$RECORD_BIN"
fi

# Test keypad design entry, auto-save, and idle timeout cancel.
ENTRY_BIN="$OUT/dropbox_design_entry_tests"
rm -f "$ENTRY_BIN" "$ENTRY_BIN.exe"
"$CXX" -std=c++11 -Wall -Wextra -Wno-unused-parameter -g -O0 \
  "${ARCH_FLAGS[@]}" \
  -DDROPBOX_FEATURE_DESIGN_STORAGE=1 \
  -I test/host/design_entry_stubs -I include -I models -I test/host \
  "${EXTRA[@]+"${EXTRA[@]}"}" \
  src/app/design_entry.cpp \
  test/host/cases_design_entry.cpp \
  -o "$ENTRY_BIN"

echo
if [ -f "$ENTRY_BIN.exe" ]; then
  "$ENTRY_BIN.exe"
else
  "$ENTRY_BIN"
fi
