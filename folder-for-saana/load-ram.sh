#!/bin/sh
# Load a lab into the Pico's RAM over the Debug Probe (SWD) and start it.
# Needed because this Pico's flash is faulty. RESET or unplugging wipes the program.
# Usage: ./load-ram.sh lab1|lab2|lab3|lab4|lab5
# Rebuilds the RAM (no_flash) binary when the source is newer than the last build.
set -e
LAB="$1"
case "$LAB" in lab1|lab2|lab3|lab4|lab5) ;; *) echo "usage: $0 lab1|lab2|lab3|lab4|lab5"; exit 1 ;; esac

HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/.." && pwd)"
# Source location differs per lab: folder-for-saana/labN.c, labN/labN.c or labN/main.c
for candidate in "$HERE/$LAB.c" "$ROOT/$LAB/$LAB.c" "$ROOT/$LAB/main.c"; do
  if [ -f "$candidate" ]; then SRC="$candidate"; break; fi
done
[ -n "$SRC" ] || { echo "No source found for $LAB"; exit 1; }

OUT="$HERE/ram-build/$LAB"
STAMP="$OUT/build/.built"
export PICO_SDK_PATH="${PICO_SDK_PATH:-/Users/vlad/Developer/pico-sdk}"
TOOLCHAIN=/Applications/ArmGNUToolchain/15.3.rel2/arm-none-eabi

if [ ! -f "$STAMP" ] || [ "$SRC" -nt "$STAMP" ]; then
  echo "Building $LAB (RAM version) from $SRC ..."
  mkdir -p "$OUT"
  cp "$SRC" "$OUT/main.c"
  sed -e 's/^pico_add_extra_outputs.*/pico_set_binary_type(${PROJECT_NAME} no_flash)\n&/' \
      -e 's/^add_executable(${PROJECT_NAME} .*)/add_executable(${PROJECT_NAME} main.c)/' \
    "$ROOT/$LAB/CMakeLists.txt" > "$OUT/CMakeLists.txt"
  cmake -S "$OUT" -B "$OUT/build" -DPICO_TOOLCHAIN_PATH="$TOOLCHAIN" > "$OUT/build.log" 2>&1
  make -C "$OUT/build" -j8 >> "$OUT/build.log" 2>&1 || { echo "Build failed, see $OUT/build.log"; exit 1; }
  touch "$STAMP"
fi

# Project names differ (e.g. lab1_dimmer), so take the one top-level ELF in the build folder.
ELF="$(find "$OUT/build" -maxdepth 1 -name '*.elf' | head -1)"
[ -n "$ELF" ] || { echo "No ELF found in $OUT/build"; exit 1; }

# Resume core1 too: while any core is debug-halted, the timer is paused and every sleep hangs.
openocd -f interface/cmsis-dap.cfg -f target/rp2040.cfg -c "adapter speed 5000" \
  -c "init" -c "reset halt" -c "load_image $ELF" \
  -c "resume 0x20000000" -c "targets rp2040.core1" -c "resume" -c "exit" 2>&1 \
  | grep -E "bytes written|Error" || true
echo "$LAB started from RAM. Open: screen /dev/cu.usbmodem* 115200"
