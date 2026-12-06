# Run Pico programs from RAM

Connect the Pico debug probe and use one of the files in this folder:

    /Users/vlad/business/c-programs/run-programs/load-ram.sh lab1.uf2
    /Users/vlad/business/c-programs/run-programs/load-ram.sh lab2.uf2
    /Users/vlad/business/c-programs/run-programs/load-ram.sh lab3.uf2
    /Users/vlad/business/c-programs/run-programs/load-ram.sh lab4.uf2
    /Users/vlad/business/c-programs/run-programs/load-ram.sh lab5.uf2
    /Users/vlad/business/c-programs/run-programs/load-ram.sh stepper-synthesizer.uf2

Call the script without arguments to see available UF2 files. It checks that a file is an RP2040 RAM image, converts it to a temporary binary, and uses OpenOCD and the debug probe to load and verify it in RAM. The Pico runs one program at a time; resetting or powering off removes it from RAM.

These UF2 files are snapshots of the source as built when copied here. If you change a lab or the synthesizer, rebuild its RAM version and replace its UF2 in this folder before using this launcher. Ordinary flash-target UF2 files cannot run using this RAM loader and will be rejected.

Lab 3 operates the dispenser motor. Follow the course instructions and use an empty dispenser when testing. Lab 5's EEPROM wiring and behavior require hardware verification. UART programs use the debug probe serial port at 115200 baud.

## Pill dispenser power-off demo (faulty flash)

This Pico's flash fails verification, so after a power cut it cannot start the
program by itself. `auto-load.sh` lets the computer do that step: the debug
probe stays powered by USB, sees the Pico go off and come back, and loads the
RAM program again within about a second.

    run-programs/auto-load.sh                # pill-dispenser.uf2 by default
    run-programs/auto-load.sh lab4.uf2       # any RAM UF2 from this folder

Stop it with Ctrl-C. On a Pico with working flash, flash the program instead
(`openocd ... program pill-dispenser/build/pill_dispenser.elf verify reset exit`).
