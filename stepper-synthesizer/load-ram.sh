#!/bin/sh
set -eu
project_dir="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
export PICO_SDK_PATH="${PICO_SDK_PATH:-/Users/vlad/Developer/pico-sdk}"
cmake -S "$project_dir" -B "$project_dir/build" -DPICO_TOOLCHAIN_PATH=/Applications/ArmGNUToolchain/15.3.rel2/arm-none-eabi
cmake --build "$project_dir/build" -j 4
openocd -f interface/cmsis-dap.cfg -f target/rp2040.cfg -c 'adapter speed 5000' \
  -c init -c 'reset halt' -c "load_image $project_dir/build/stepper_synthesizer.elf" \
  -c 'resume 0x20000000' -c 'targets rp2040.core1' -c resume -c exit
