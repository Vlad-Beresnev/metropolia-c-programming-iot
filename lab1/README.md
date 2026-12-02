# Lab 1 — GPIO Buttons and PWM Dimmer

## Purpose

This firmware controls the three LEDs on the course Pico board with three physical buttons.

## Current status

- The source code is in main.c.
- Hardware behaviour has not yet been tested on the real Pico board.
- The laboratory work is complete only after an in-person demonstration on the device.

## Hardware mapping

| Component | GPIO | Configuration | Action |
|---|---:|---|---|
| SW0 | 9 | Input with pull-up | Increases brightness. |
| SW1 | 8 | Input with pull-up | Turns LEDs on/off. |
| SW2 | 7 | Input with pull-up | Decreases brightness. |
| LED 1, 2, 3 | 20, 21, 22 | PWM outputs | Use the same brightness. |

The buttons are connected to ground. With the pull-up enabled, a pressed button reads as logic 0.

## Implemented behaviour

- SW1 toggles all LEDs between ON and OFF.
- Holding SW1 cannot toggle LEDs repeatedly; it must be stably released first.
- While LEDs are on, holding SW0 gradually increases brightness and holding SW2 gradually decreases it.
- SW0 and SW2 do nothing while LEDs are off.
- A normal OFF → ON cycle preserves the previous brightness.
- If LEDs are logically on but brightness is 0%, SW1 restores 50% brightness.
- PWM configuration: Pico system clock 125 MHz / 125 = 1 MHz; wrap = 999 produces 1 kHz PWM.

GPIO 20 and GPIO 21 share one PWM slice; GPIO 22 uses a second slice. The code configures each slice once.

## Development environment: MacBook Air, macOS, VS Code

VS Code and Terminal are sufficient. CLion is optional.

### 1. Apple Command Line Tools

Check whether they are already installed:

~~~
xcode-select -p
~~~

If no developer directory is found:

~~~
xcode-select --install
~~~

### 2. Install Pico development tools

~~~
brew update
brew install cmake python git picotool
brew install --cask gcc-arm-embedded
~~~

The gcc-arm-embedded cask contains the complete Arm bare-metal toolchain, including the C libraries needed by the Pico linker.

### 3. Download the Pico SDK

Replace <macOS-user> with the macOS account name:

~~~
mkdir -p /Users/<macOS-user>/Developer
git clone https://github.com/raspberrypi/pico-sdk.git /Users/<macOS-user>/Developer/pico-sdk
git -C /Users/<macOS-user>/Developer/pico-sdk submodule update --init
~~~

Persist the paths for new Terminal sessions:

~~~
echo 'export PICO_SDK_PATH=/Users/<macOS-user>/Developer/pico-sdk' >> /Users/<macOS-user>/.zshrc
echo 'export PICO_TOOLCHAIN_PATH=/Applications/ArmGNUToolchain/15.3.rel2/arm-none-eabi' >> /Users/<macOS-user>/.zshrc
source /Users/<macOS-user>/.zshrc
~~~

If Homebrew installs a newer toolchain, check the actual directory under /Applications/ArmGNUToolchain/ and use that version in PICO_TOOLCHAIN_PATH.

Verify the setup:

~~~
test -f "$PICO_SDK_PATH/pico_sdk_init.cmake" && echo "SDK OK"
cmake --version
arm-none-eabi-gcc --version
~~~

## Build

Open Terminal in this laboratory directory and run:

~~~
cmake --fresh -S "$PWD" -B "$PWD/build" -DPICO_TOOLCHAIN_PATH="$PICO_TOOLCHAIN_PATH"
cmake --build "$PWD/build"
~~~

A successful build ends with:

~~~
[100%] Built target lab1_dimmer
~~~

The firmware file is build/lab1_dimmer.uf2.

If the linker reports cannot find -lc or cannot find -lg, verify PICO_TOOLCHAIN_PATH and rerun the configuration command with --fresh.

## Connecting Pico to a USB-C-only MacBook Air

A standard Pico/Pico W normally has a Micro-USB port. Use either:

- a USB-C to Micro-USB cable that supports data transfer; or
- a USB-C hub/adapter and a USB-A to Micro-USB data cable.

A charge-only cable powers the Pico but does not create the RPI-RP2 drive. Do not connect the board GPIO pins to the MacBook; use only the Pico USB port.

## Flashing and testing on the real board

1. Build the project.
2. Disconnect the Pico if it is connected.
3. Hold the BOOTSEL button.
4. Connect the USB data cable to the MacBook Air. On the course board, hold BOOTSEL and press RESET if that is the available reset method.
5. Release BOOTSEL after Finder mounts a drive named RPI-RP2.
6. Copy build/lab1_dimmer.uf2 to RPI-RP2. The drive disappearing after the copy is normal: the Pico reboots into the new firmware.
7. Verify:
   1. Press SW1 once: all LEDs turn on at roughly 50%.
   2. Hold SW1: LEDs must not toggle repeatedly.
   3. Hold SW0: all LEDs should brighten smoothly.
   4. Hold SW2: all LEDs should dim smoothly.
   5. When LEDs are off, holding SW0 or SW2 must not change saved brightness.
   6. OFF → ON must restore the previous brightness.
   7. At 0% while LEDs are logically on, pressing SW1 must restore 50%.

## Before the demonstration

Bring the MacBook Air, USB-C cable/adapter, and the current build/lab1_dimmer.uf2. Demonstrate every requested scenario on the physical board.

