# Limits

What this emulator can't do, or does differently from a real Aquarius+.

## Speed, on the board

Measured with `source/tests/speed/speed.py`, on 23rd December 2026. At the normal speed (3.58MHz) and at 7.16MHz, every program tried holds 59.9 frames a second, all of them shown, with half of core 0 or more to spare.

**Unlimited turbo** (`SET SPEED 3`) is 28.6MHz on the real one. The board can't do that, so the Z80 gets as many cycles as fit in each 60th of a second : 23MHz for the `mdraw` demo. The PC does all of it.

**Turbo**, in the menu, is as fast as it will go :

| Program | Z80 | Frames a second |
| --- | --- | --- |
| BASIC, waiting | 23.8MHz | 398 |
| BASIC, a loop | 18.4MHz | 308 |
| JetPac | 23.9MHz | 200 |
| AQcadia | 15.4MHz | 257 |
| Tetris | 10.4MHz | 174 |
| Gauntlet demo | 21.7MHz | 363 |

A program that writes to the video memory all the time, while everything is shown (tiles, 64 sprites and text), has about 54 of its 60 frames shown. The Z80 still keeps its speed. No real program does this, that we know of.

## Differences

- Print Screen is the emulator's menu, and Scroll Lock its debugger, so programs don't see them.
- The first screen is skipped unless the menu says otherwise. Then Ctrl-C there, a warm start, isn't possible.
- The cartridge isn't remembered when the board is turned off.
- A `tcp://` address where nobody is listening fails when it is opened. The real one opens it, and fails when it is read.
- The board uses its Ethernet socket. It has no WiFi.
- Files are read and written with no delay that a program can see. On a real one the ESP32 takes a little time over each byte.
- There is no MIDI input, cassette or printer.
- plusBASIC's own faults are here too, as it is the same ROM : v0.71p's `GET SCREEN` and `PUT SCREEN` crash, so the Horoscope demo does.
