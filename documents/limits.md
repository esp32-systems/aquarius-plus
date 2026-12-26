# Limits

What this emulator can't do, or does differently from a real Aquarius+.

## Speed, on the board

Measured with `source/tests/speed/speed.py`, on 26th December 2026. At the normal speed (3.58MHz) and at 7.16MHz, every program tried holds 59.9 frames a second, all of them shown, and takes 7 to 17% of core 0.

**Unlimited turbo** (`SET SPEED 3`) is 28.6MHz, as on the real one : the `mdraw` demo uses it, and takes 41% of core 0.

**Turbo**, in the menu, is as fast as it will go :

| Program | Z80 | Frames a second |
| --- | --- | --- |
| BASIC, waiting | 59MHz | 991 |
| BASIC, a loop | 44MHz | 734 |
| JetPac | 57MHz | 476 |
| AQcadia | 49MHz | 826 |
| Tetris | 47MHz | 783 |
| `mdraw` | 72MHz | 150 |

Running the program from PSRAM, not flash (`CONFIG_SPIRAM_XIP_FROM_PSRAM`), was tried, and makes no difference.

A program that writes to the video memory all the time, while everything is shown (tiles, 64 sprites and text), had about 54 of its 60 frames shown when it was last measured, on 23rd December. No real program does this, that we know of.

## Differences

- Print Screen is the emulator's menu, and Scroll Lock its debugger, so programs don't see them.
- The first screen is skipped unless the menu says otherwise. Then Ctrl-C there, a warm start, isn't possible.
- The cartridge isn't remembered when the board is turned off.
- A `tcp://` address where nobody is listening fails when it is opened. The real one opens it, and fails when it is read.
- The board uses its Ethernet socket. It has no WiFi.
- Files are read and written with no delay that a program can see. On a real one the ESP32 takes a little time over each byte.
- There is no MIDI input or printer.
- Tapes are `.caq` files only, not sounds. The tape moves only while a program reads it, and goes back to the start at its end. Its time is the Z80's, so it loads at any speed.
- plusBASIC's own faults are here too, as it is the same ROM : v0.71p's `GET SCREEN` and `PUT SCREEN` crash, so the Horoscope demo does.
