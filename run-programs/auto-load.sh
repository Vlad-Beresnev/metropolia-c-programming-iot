#!/bin/sh
# Faulty-flash workaround: load a RAM program every time the Pico powers up.
# The Debug Probe stays powered by the computer, so it can see the Pico
# disappear (power off) and come back (power on).
set -u
program_dir="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
program="${1:-pill-dispenser.uf2}"
[ -f "$program_dir/$program" ] || { echo "Firmware not found: $program" >&2; exit 1; }

# Succeeds only when the Pico answers over SWD.
pico_is_on() {
  openocd -f interface/cmsis-dap.cfg -f target/rp2040.cfg -c 'adapter speed 5000' \
    -c init -c 'mdw 0xd0000000' -c exit >/dev/null 2>&1
}

was_on=false
echo "Watching the Pico; $program is loaded at every power-on. Ctrl-C to stop."
while true; do
  if pico_is_on; then
    if [ "$was_on" = false ]; then
      echo "$(date +%T) Pico is on: loading $program"
      "$program_dir/load-ram.sh" "$program" >/dev/null 2>&1 \
        && echo "$(date +%T) loaded" || echo "$(date +%T) load failed, retrying"
      pico_is_on && was_on=true
    fi
  elif [ "$was_on" = true ]; then
    echo "$(date +%T) Pico is off"
    was_on=false
  fi
  sleep 1
done
