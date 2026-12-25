# aquarius-plus

### Aquarius+ emulation on the ESP32-P4-PC board

This is an emulator for the [Aquarius+](https://github.com/fvdhoef/aquarius-plus), a modern computer that grew out of Mattel's Aquarius : its Z80, 512K of RAM, video (text, tiles, bitmaps and sprites), two AY-3-8910 sound chips, and the ESP32 that gives it files and the network. It starts in plusBASIC. Its ROMs aren't here : `documents/roms.md` says how to get them, and where they go.It runs on the Olimex ESP32-P4-PC (HDMI, USB keyboard, SD card) and, the same code, on a PC.

`documents/limits.md` has how fast it is, and what differs from a real one.

| | |
| :-: | --- |
| **The video** | Every mode, and changes in the middle of the picture. It is tested pixel by pixel against a separate model. |
| **Speed** | Real speed at 60 frames a second, with 7.16MHz, and unlimited turbo as far as there is time for. **Turbo**, in the menu, is as fast as it will go : 10 to 24MHz on the board. |
| **Files** | The SD card, or a directory on the PC. |
| **The network** | `http://`, `https://` and `tcp://` addresses open as files, over the board's Ethernet. |
| **Controllers** | USB gamepads are the hand controllers, or the keyboard can be. Programs can read the gamepads and a USB mouse. |
| **Cartridges** | From the menu, or with `RUN` : 8K, 16K, and up to 64K. |
| **The menu** | Print Screen : resetting, speed, video, controllers, the network, cartridges, saving the text screen. |
| **The debugger** | Scroll Lock, on the board and the PC : registers, code, memory, stepping and a breakpoint. |
| **`control.py`** | Controls either from the PC : files, typing, the screen, memory, pictures, measuring. |

## Quick start

On the PC (CMake, a C compiler, SDL3, and libcurl for `http://`) :

```
make -C source/aquarius run
```

On the board (PlatformIO), connected by its USB-C socket :

```
make -C source/aquarius upload
```

## Documents

| | |
| --- | --- |
| `documents/usage.md` | How to build it and use it |
| `documents/roms.md` | The ROMs it needs, and where to get them |
| `documents/limits.md` | How fast it is, and what is different |
| `documents/todo.md` | What is still to be done |
| `documents/enhancements.md` | What it has that a real one doesn't |
| `documents/validation.md` | Programs that were tried |
| `documents/development/hardware.md` | The Aquarius+'s hardware, as emulated |
| `documents/components` | Each part of the emulator |
| `documents/control.md` | Controlling it from a PC |
| `documents/development/tests.md` | The scripts, and the tests |
| `documents/development/sources.md` | Where the facts came from |
| `documents/development/changes.md`, `plans.md`, `aistatus.md` | What has changed, the plan, and where it is now |

## Acknowledgements

- Frank van den Hoef's Aquarius+, and Curtis Kaylor's plusBASIC.
- The authors of the demos and games it was tested with, which are on the Aquarius+'s own SD card.

The emulator is by Paul Robson and claude.ai. None of the Aquarius+'s code is in it.
