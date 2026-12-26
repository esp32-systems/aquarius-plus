# Status, for an AI picking this up

**Version 1.2 is released**, and its own files were tried on Linux, Windows (Wine) and the board, where it keeps to full speed (26th December 2026).

Started 23rd December 2026, so that another model (or person) can carry on. It stands alone : read this first, then `plans.md`, then the document for the part you are working on.

Keep it up to date : at the end of each phase, and when you finish a piece of work, change "Where it is now" and "What is left". What has changed goes in `changes.md`.

**The Commodore 128 (`/aux/systems/commodore-128`) is the reference design** for all of these emulators. `/aux/systems/common/reference.md` says what that is : layout, build, modules, comments, documents, and how the work is done. Follow it. What is outstanding is in `../todo.md`.

## What it is

An emulator of the Aquarius+ (https://github.com/fvdhoef/aquarius-plus) : a Z80, 512K of RAM, text, tiles, bitmaps and sprites, two AY-3-8910s, and an ESP32 that gives it files and the network. It is to run on the Olimex ESP32-P4-PC (HDMI, USB keyboard, SD card) and, from the same code, on a PC with SDL3. Only the hardware layer differs. It is C, with Python scripts.

`usage.md` is how to use it, `components/` has each part, and `tests.md` all the tests.

The owner is Paul Robson.

## Where it is now

- Phases 1 to 13 are finished, but for one box each of phases 10 and 12 : the framework ; the Z80, memory, ports, lines and interrupts ; the debugger and `control.py` ; the ESP32's messages and files ; text and the keyboard ; graphics ; sound ; controllers and the mouse ; the menu ; the network.
- **plusBASIC works, on the PC and the board** : programs, `SAVE`, `LOAD`, `DIR` and `CD`.
- Tiles, bitmaps, sprites and priority match a model of the video, pixel by pixel. Demos and games look right (Gauntlet, JetPac, Tetris, AQcadia).
- **A line is drawn on core 1, and a write to the video, character or text RAM waits for the lines before it** : so changes in the middle of the picture are exact. Lines are made 320 wide unless there is 80 column text.
- `source/tests/video/speed.py` measures the worst pictures on the board : the Z80 always keeps up, but some were drawn at 40 frames a second. The worst are now 54.
- Sound : the AYs match a simple model exactly, frequencies are right to 0.1%, and a sampled voice played by the board matches its file. It takes 6% of core 1. **Nobody has listened to it yet.**
- Gamepads work the hand controllers, and give programs their sticks, triggers and buttons. JetPac was played with one. `source/tests/input` pretends that pads and a mouse are plugged in.
- The user has tried a real keyboard, mouse and SNES style pad on the board, with `inputtest.aqx` : all work.
- The menu (Print Screen) has the resets, speed (Normal, 7.16MHz, Turbo : the user wants flat out called Turbo), video timing, skipping the first screen (on to start with, a temporary patch in `aquarius_machine.c`), hand controller by keys, mouse speed, a cartridge, the network, the time zone, and saving the text screen. The settings are in `/aquarius.cfg` ; the cartridge isn't kept. `source/tests/menu/menu.py` tests it.
- `control.py`'s RESET command shows the first screen, for the tests, unless it is asked to skip it.
- The board's card has `/aquarius`, with JetPac, AQcadia, Tetris and TheValley, and `/inputtest.aqx`, put there for tests.
- The network : `source/components/network`. A thread of its own does the requests (core 1 on the board), so the machine carries on. The board's Ethernet pins are from Olimex's Rev D schematic, and are the same as ESP-IDF's defaults. `source/tests/network/network.py` runs a small server on the PC, and tests every reply (72 checks, on both). `control.py`'s NETWORK command can pretend that the cable is out ; nobody has really pulled it.
- `telnet.aqx` and ISS-Map work on both. `myip.bas` works with a local server ; its own site, api.myip.com, was not answering anyone. That is phase 10's open box : try it again.
- The board's card has `/net/telnet.aqx`, `/util/myip.bas` and `/aquarius/ISS-Map` too, and its flash has its own layout (`source/environment/board/partitions.csv`).
- Speed : `source/tests/speed/speed.py` measures real programs ; the figures are in `limits.md`. Waiting for memory isn't what limits the Z80 (more of it in internal RAM, or a 256K cache, make no difference).
- Compatibility : everything tried from the SD card runs, but the two demos below. A real 64K cartridge hasn't been tried, as there isn't one here. The Valley has a title page before its first question. CP/M has one drive, `/cpm/disk-a.dsk` : other disks are copied over that name (the board's is Zork). DevStudio puts a compiled program in `out/out`.
- Phase 14, the Z80's speed, is next. The user added phase 14, the Z80's speed, and the 64K cartridges in phase 12. There are no 64K ones on the upstream SD card.

## Not the emulator's fault

- plusBASIC v0.71p's `GET SCREEN` and `PUT SCREEN` crash : they call the graphics ROM (page 63), but the code is in the auxiliary one. The Horoscope demo uses them.
- Some of the old demos don't suit it : Gauntlet's `FILL SCREEN` goes to row 24 (it allows 23), and Bitmaps does `CLS` with the text off.
- The mouse demo's pointer doesn't show, as its `SCREEN` leaves sprites off now.

`plans.md` has a tickbox for each part, ticked when that part is finished and checked. It is the exact state.

## Build and run

```
make -C source/aquarius emulator             build it for the PC, as build/aquarius
run/aquarius.sh [options]                    run it (build/aquarius --help)
make -C source/aquarius upload               build it, and write it to the board (/dev/ttyACM0)
python3 source/scripts/control.py -h          control it, on the board (or -r, the PC's with -control)
make -C source/tests/machine                 the machine's test, on the PC
python3 source/scripts/control.py test source/tests/machine/build/machine.bin      the same, on the board
python3 source/tests/esp32/esp32.py           the ESP32's test, on the board (or -r, as above)
python3 source/tests/video/video.py           the same for the video, and keyboard/keyboard.py and basic/basic.py
python3 source/tests/network/network.py        the network
make -C source/tests/sound                     the sound (sound/play.py for what is really played)
python3 source/scripts/boardlog.py 10        reset the board, and show its log for 10 seconds
```

The board build takes about a minute, and downloads TinyUSB and ESP-IDF the first time. The ROMs aren't built in : `../roms.md`.

## The upstream emulator

`/aux/claude/old/AquariusPlusEmu/aqplus-emu` is the Aquarius+ project's own emulator, built, to run beside this one for comparison. It isn't always right : see `sources.md`. Its `sdcard` directory is the software to test with (`-storage /aux/claude/old/AquariusPlusEmu/sdcard`) ; copy it before running anything that writes.

## Working rules

- Commit at the end of each stage, and push it : that is routine (the owner, 25th December 2026). It is https://github.com/esp32-systems/aquarius-plus, which is public. GitHub builds each push, and makes the releases : `github.md`, which says what to check first.
- **Only the owner's own code is copied**, from the projects in `/aux/claude` and `/aux/systems`. `c65-emulator` is the base. Parts of it are adapted from xemu, and are not used : `plans.md` lists them. Nobody else's code is copied. The upstream sources are read for facts, which are listed in `sources.md`. ROMs are data, and are fine.
- Go from one phase to the next without stopping.
- **Tick each part of `plans.md` as it is done**, straight after the check that shows it, never several at the end. A part that only partly works is not ticked, and has a note saying what is wrong.
- **On the board the Z80 has core 0**, with only what must be there (the machine, and short things between frames). Video, sound, USB and any new task go on core 1.
- Commit messages : `Part : what changed`, then why.
- Source files start with the boxed header (Name, Purpose, Date, Author). The style is the C65's : comments aligned in a column, `/** @brief */` on functions. New code is commented.
- Documents are in short plain sentences, with " : " before an explanation. If something the user can see changes, change its document.
- A new part has to be added in two places : `source/components/CMakeLists.txt` (board) and `source/runtime/CMakeLists.txt` (PC).
- Test what a change affects, not everything every time.

## What is left

`../todo.md`.
