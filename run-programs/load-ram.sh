#!/bin/sh
set -eu
program_dir="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
if [ "$#" -ne 1 ]; then
  echo "Usage: $0 PROGRAM.uf2"
  echo "Available programs:"
  for program in "$program_dir"/*.uf2; do [ -f "$program" ] && basename "$program"; done
  exit 1
fi
case "$1" in */*|.|..) echo "Use a UF2 filename from $program_dir, not a path." >&2; exit 1 ;; esac
case "$1" in *.uf2) ;; *) echo "Use a filename ending in .uf2" >&2; exit 1 ;; esac
firmware="$program_dir/$1"
[ -f "$firmware" ] || { echo "Firmware not found: $1" >&2; exit 1; }
temp_bin="$(mktemp "${TMPDIR:-/tmp}/pico-ram.XXXXXXXX")"
trap 'rm -f "$temp_bin"' EXIT HUP INT TERM
python3 "$program_dir/uf2-to-ram.py" "$firmware" "$temp_bin"
openocd -f interface/cmsis-dap.cfg -f target/rp2040.cfg \
  -c 'adapter speed 5000' -c init -c 'reset halt' \
  -c "load_image $temp_bin 0x20000000 bin" \
  -c "verify_image $temp_bin 0x20000000 bin" \
  -c 'resume 0x20000000' -c 'targets rp2040.core1' -c resume -c exit
printf '\n%s loaded and verified in RAM.\n' "$1"
printf 'For labs with UART output, open the debug probe serial port at 115200 baud.\n'
