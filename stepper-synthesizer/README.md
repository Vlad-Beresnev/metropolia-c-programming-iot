# Stepper synthesizer

Experimental single-motor synthesizer for the course Pico W board. The firmware runs from RAM and communicates through the debug probe UART at 115200 baud. Use an ANSI-capable terminal such as `screen`.

Load with:

    /Users/vlad/business/c-programs/stepper-synthesizer/load-ram.sh

## Compose

The initial screen is Compose mode. Each key plays a short note:

    z x c v b n m  lowest octave
    a s d f g h j
    q w e r t y u
    1 2 3 4 5 6 7  highest octave

Space arms a sharp for the next note; Esc cancels it. E and B have no sharp key. Tab or Enter switches to Listen mode.

## Listen

The screen shows the mode, selected song, state, timer, progress bar, and commands. Press a number to select and play; Space pauses or resumes; S stops; the left and right arrow keys play the previous and next songs; Tab or C returns to Compose mode.

The player selects one note at a time from the classical MIDI files. It cannot reproduce simultaneous notes or dynamics. Smoke on the Water contains only the supplied opening riff and its variations. The physical pitch and usable range remain uncalibrated; fast switching may vibrate the motor without turning it. Use with an empty dispenser.

See `scores/SOURCES.md` for the public-domain MIDI sources. `tools/generate_songs.py` regenerates `songs.h` using Python and the `mido` package.
