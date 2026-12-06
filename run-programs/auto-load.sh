#!/bin/sh
# Faulty-flash workaround: load a RAM program every time the Pico powers up.
# The Debug Probe stays powered by the computer, so it can see the Pico
# disappear (power off) and come back (power on).
set -u
program_dir="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
program="${1:-pill-dispenser.uf2}"
[ -f "$program_dir/$program" ] || { echo "Firmware not found: $program" >&2; exit 1; }

# Two copies would fight over the probe and reset the Pico again and again.
lock="${TMPDIR:-/tmp}/pico-auto-load.lock"
if ! mkdir "$lock" 2>/dev/null; then
  echo "auto-load.sh is already running (remove $lock if it is not)." >&2
  exit 1
fi
trap 'rmdir "$lock"' EXIT
trap 'exit 130' INT TERM

# Succeeds only when the Pico answers over SWD.
pico_is_on() {
  openocd -f interface/cmsis-dap.cfg -f target/rp2040.cfg -c 'adapter speed 5000' \
    -c init -c 'mdw 0xd0000000' -c exit >/dev/null 2>&1
}

OFF_CHECKS=3  # failed checks in a row before the Pico counts as off
was_on=false
misses=0
echo "Watching the Pico; $program is loaded at every power-on. Ctrl-C to stop."
while true; do
  if pico_is_on; then
    misses=0
    if [ "$was_on" = false ]; then
      echo "$(date +%T) Pico is on: loading $program"
      if "$program_dir/load-ram.sh" "$program" >/dev/null 2>&1; then
        echo "$(date +%T) loaded"
        was_on=true
      else
        echo "$(date +%T) load failed, retrying"
      fi
    fi
  else
    misses=$((misses + 1))
    if [ "$was_on" = true ] && [ "$misses" -ge "$OFF_CHECKS" ]; then
      echo "$(date +%T) Pico is off"
      was_on=false
    fi
  fi
  sleep 1
done
