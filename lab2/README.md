# Lab 2 — GPIO Interrupts and Rotary Encoder

## Purpose

This firmware controls the three LEDs on the course Pico board using a rotary encoder and a GPIO interrupt.

## Current status

- The source code is in main.c.
- The project has been built successfully and produces build/lab2_encoder_dimmer.uf2.
- Real LED, button, and rotary-encoder behaviour has not yet been tested.
- The laboratory work requires an in-person demonstration of the working device.

## Hardware mapping

| Component | GPIO | Configuration | Action |
|---|---:|---|---|
| LED 1, 2, 3 | 20, 21, 22 | PWM outputs | Use the same brightness. |
| Rot_A | 10 | Input without an internal pull-up/pull-down | A rising edge creates a turn event. |
| Rot_B | 11 | Input without an internal pull-up/pull-down | Determines direction at a Rot_A rising edge. |
| Rot_Sw | 12 | Input with pull-up | A low level means the button is pressed. |

## Implemented behaviour

- Pressing Rot_Sw toggles LEDs on/off.
- Rot_Sw must be stably released before the next toggle.
- Button contacts are debounced using three equal samples 10 ms apart.
- Clockwise rotation increases brightness; counter-clockwise rotation decreases it.
- Encoder rotation does not change saved brightness while LEDs are off.
- A normal OFF → ON cycle restores the previous brightness.
- If LEDs are logically on at 0%, pressing Rot_Sw sets brightness to 50% without turning LEDs off.
- PWM configuration: 125 MHz / 125 = 1 MHz; wrap = 999 produces 1 kHz PWM.

## Interrupt architecture

The encoder_callback ISR does not change LEDs or brightness. It reads Rot_B, converts the turn into +1 or -1, and adds the event to a PicoSDK queue_t.

The main loop removes queued events and changes brightness. This prevents the race condition that would occur if an ISR and the main loop modified a shared counter directly. The ISR uses queue_try_add, so it never waits inside an interrupt.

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

## VS Code IntelliSense

The compiler is the source of truth; a missing-header warning in VS Code does not by itself prove that a Pico build fails. If VS Code cannot find pico/stdlib.h:

1. Add the following immediately after project(...) in CMakeLists.txt:

~~~
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
~~~

2. Configure the project once.
3. Install the Microsoft C/C++ extension.
4. In Workspace Settings, set C_Cpp.default.compileCommands to the absolute path of this project's build/compile_commands.json.
5. Run Developer: Reload Window from the Command Palette.

## Build

Open Terminal in this laboratory directory and run:

~~~
cmake --fresh -S "$PWD" -B "$PWD/build" -DPICO_TOOLCHAIN_PATH="$PICO_TOOLCHAIN_PATH"
cmake --build "$PWD/build"
~~~

A successful build ends with:

~~~
[100%] Built target lab2_encoder_dimmer
~~~

The firmware file is build/lab2_encoder_dimmer.uf2.

If the linker reports cannot find -lc or cannot find -lg, verify PICO_TOOLCHAIN_PATH and rerun the configuration command with --fresh.

## Connecting Pico to a USB-C-only MacBook Air

A standard Pico/Pico W normally has a Micro-USB port. Use either:

- a USB-C to Micro-USB cable that supports data transfer; or
- a USB-C hub/adapter and a USB-A to Micro-USB data cable.

A charge-only cable powers the Pico but does not create the RPI-RP2 drive. Do not connect the board GPIO pins to the MacBook; use only the Pico USB port.

## Flashing and testing on the real rotary encoder

1. Build the project.
2. Disconnect the Pico if it is connected.
3. Hold the BOOTSEL button.
4. Connect the USB data cable to the MacBook Air. On the course board, hold BOOTSEL and press RESET if that is the available reset method.
5. Release BOOTSEL after Finder mounts a drive named RPI-RP2.
6. Copy build/lab2_encoder_dimmer.uf2 to RPI-RP2. The drive disappearing after the copy is normal: the Pico reboots into the new firmware.
7. Verify:
   1. All three LEDs start at roughly 50%.
   2. Press and hold Rot_Sw: LEDs must toggle only once.
   3. Release and press Rot_Sw again: LEDs must turn on with saved brightness.
   4. Rotate clockwise: brightness should increase.
   5. Rotate counter-clockwise: brightness should decrease.
   6. Turn the encoder while LEDs are off, then turn LEDs on: saved brightness must not change.
   7. Reduce brightness to 0% while LEDs are on, then press Rot_Sw: brightness must become 50% and LEDs must remain logically on.
   8. Repeatedly press and release Rot_Sw: contact bounce must not create multiple toggles.

If the physical directions are reversed, swap -1 and 1 in encoder_callback, rebuild the project, and flash the new .uf2 file.

## Before the demonstration

Bring the MacBook Air, USB-C cable/adapter, and the current build/lab2_encoder_dimmer.uf2. Be ready to explain why the ISR adds an event to a queue and the main loop changes brightness.

