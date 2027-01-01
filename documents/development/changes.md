# Changes

What has changed, newest first ; `git log` has the details.

## 1st January 2027 : version 1.6

- **Ctrl-F11 opens the menu**, and closes it. It was Print Screen, which Windows and Linux use for a picture of the screen. Print Screen is now an ordinary key.
- **The Windows and Linux downloads have `control.py`**, which works the emulator from a script or the command line. It needs Python 3. `control.md` has its commands.
- `install.md` explains the launcher, which keeps several emulators on the board.

## 1st January 2027 : version 1.5

- **On the SD card, everything but the ROMs is in `/software/aquarius-plus`**, which was `/aquarius-plus`. Move yours, or it won't find them. That is the games, the disks, and the settings. The ROMs stay in `/systems/roms/aquarius-plus`.
- **On the PC, a file is started by its name by itself**, as the last thing on the line. `-start` is for one on the storage. `usage.md` has them.
- The parts that the emulators have in common are in one place, https://github.com/esp32-systems/components, as `source/shared`. Nothing is different to use. A `git clone` needs `--recurse-submodules`, or the first `make` fetches it.

## 29th December 2026 : version 1.4

- **On the SD card, the ROMs go in `/systems/roms/aquarius-plus`**, which were in `/roms`. **Everything else is in `/aquarius-plus`**, which was `/aquarius`. Move yours, or it won't find them.
- **A quick tap of Scroll Lock always stops it for the debugger**, and quick taps of the debugger's own keys work too. One that was let go before the debugger looked was missed.
- **On the board, the Aquarius's card is `/aquarius-plus`** : it no longer sees the rest of the SD card. So `/cpm/disk-a.dsk` is `/aquarius-plus/cpm/disk-a.dsk` on the card. Move yours there.
- **The lists of files show everything.** What can't be used here is grey, after the rest.

## 28th December 2026 : version 1.3

- **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift, on a board that has the launcher.
- **`control.py` is the same in every one of these emulators.** What is only for this one is in `machine.py`, beside it. All the commands are in `documents/control.md`. Some have changed : `run` takes its frames in decimal. It can `try` a file from the PC, and `shot` takes PNG or PPM.
- **The debugger's keys are the same in every one of these emulators.** Up and Down move its memory, and Escape runs it. They are all in `documents/usage.md`.
- **The debugger's cycles are those since the frame began**, in decimal.
- **The debugger's names are green and its values cyan**, in columns.

## 26th December 2026 : version 1.2

- **The cassette works** : `CLOAD` and `CSAVE`, with `.caq` files. Choose one in the menu, or with `-tape`. They load flat out, unless the menu says not to.
- What it does on the board was measured again : its Z80 is 2 to 4 times as quick as it was when it was first released.

## 26th December 2026 : version 1.1

- **The board's green LED flashes while something loads.**
- **"Run a program" in the menu** starts a `.baq`, `.aqx` or `.bas` from `/aquarius`. A cartridge is chosen separately.
- **The menu has the debugger's letters**, which are easier to read.
- **The menu doesn't flash** as the selection moves : only the rows that changed are drawn.
- **In a list of files, a letter goes to the first name that starts with it**, and again to the next.

## 25th December 2026

### GitHub builds it, and it is as the reference says

- A Linux version, a Windows one, and a file for the board, on each push, and a release for each tag. `github.md`.
- It is under the MIT licence, with the parts by others in `NOTICE`. `install.md` says how to put it on the board or run it on Windows.
- ROMs are loaded into PSRAM, so the internal memory is left for the machine.
- **The Z80 is the Next's**, which reads its code through a pointer (`sources.md`). It passes ZEXDOC, ZEXALL and every test here.
- Ctrl-F12 is turbo. `-load` and `-dump`, as on the others. The settings are in `aquarius.cfg` ; the old `aqplus.cfg` is still read.
- `esp32.py` wanted "not found" when there is no controller. The real firmware (`KbHcEmu.cpp`) answers with zeros, as this does, so the test was put right.

### ROMs are files on the SD card

- They aren't built in. Each is a file in `/roms/aquarius/`, read when it starts (`components/roms`). It lists any that are missing, and waits. `../roms.md`.
- The ROMs were taken out of the history too, at the owner's request, so every commit's ID from before then has changed.
- `getroms.py` fetches them, and `control.py roms` sends them to the board.
- The menu and settings are in the application, `source/aquarius`. The machine is given the menu's key handler (`AQSetKeyFilter()`), and `control` its text (`CTLSetMenu()`).

### The C128 is the reference design

- The shared parts (`common`, `display`, `storage`, `sound`'s header, the board's build and the PC's `runtime`) are the C128's newer ones.
- The documents are arranged as the C128's are, with `todo.md`, `enhancements.md` and `validation.md` added.

## 23rd December 2026

### Phase 13 : documents

- `README.md`, `usage.md`, and a document for each component and script.
- `control.py` has `cartridge` and `network`.
- The board's clock could be seconds slow for a while after it started : it asked for the time before it had an address.

### Phase 12 : compatibility

- The demos, games, cartridges, DevStudio and CP/M from the Aquarius+'s SD card were run on the PC, and a selection of them on the board. Nothing in the emulator needed changing.

### Phase 11 : speed on the board

- `source/tests/speed/speed.py` plays real programs, and measures them at each speed. All of them hold 60 frames a second, at the normal speed and at 7.16MHz.
- Unlimited turbo gives the Z80 as many cycles as there is time for. `mdraw` showed 12 frames a second, and now shows all 60.
- 64K more internal RAM is free. The Z80's code in internal RAM, and a bigger cache, were tried : neither was faster.
- `limits.md` has the speeds, and what differs from a real one.

### Phase 10 : networking

- Programs can open `http://`, `https://` and `tcp://` addresses, on the PC and the board. The board uses its Ethernet socket.
- The menu shows the network's address, or what is wrong, and turns it off. It has the time zone too.
- The board's clock is set from the network, so `DATETIME$` and the dates of files are right.
- The program is too big for ESP-IDF's usual 1MB, so `partitions.csv` gives it 8MB of the flash.
- A `control.py` command that took over 10 seconds lost the connection. It doesn't now.

### Phase 9 : the menu

- Print Screen opens the menu : reset, speed, video timing, input settings, a cartridge, and saving the text screen. The settings are kept in `aqplus.cfg` on the storage.
- It starts straight in BASIC. The first screen ("Press RETURN key to start") can be turned back on in the menu.
- The debugger has an empty line above and below, and its disassembly is in lower case.

### Phase 8 : controllers and the mouse

- Gamepads work the two hand controllers : the stick or D-pad is the disc, and A, B, X, Y and the shoulders are K1 to K6. The keyboard can be the first one (the menu will choose it).
- Programs can read a gamepad's sticks, triggers and buttons, and the mouse. On the PC the mouse follows the pointer.
- Escape is Ctrl and C in the key matrix, as on the real one.
- `inputtest.aqx` (in `source/tests/input`) shows every key, the mouse and the pads as they are used. `make live` there runs it on the board, and lists what is seen to work.

### Phase 7 : sound

- The two AYs, the DAC and the beeper are tested (`source/tests/sound`), and what the board's codec is given.
- An AY skips to its next change that can be heard. Sound went from 29% of core 1 to 6%.
- `-wav` records the sound (PC).

### Phase 6 : graphics

- Tiles, both bitmaps, sprites and priority are tested against the model, on the PC and the board.
- A write to the video's memory waits for the lines before it to be drawn, so changes in the middle of the picture are exact on the board too.
- Lines are drawn 4 pixels at a time, and 320 wide where they can be. `control.py`'s `bench` and `cores` show how long a line takes, and `source/tests/video/speed.py` measures the worst.
- Typing (`-type`, `control.py type`) waits until something is waiting for a key.

### Phase 5 : text and the keyboard

- plusBASIC works, with files, on the PC and the board.
- 40 and 80 column text, and the palette, match a separate model of the video, pixel by pixel (`source/tests/video`).
- The key matrix and the keyboard buffer (`source/tests/keyboard`). **Ctrl-Escape** resets.
- `-type` and `-run`, and `control.py`'s `type` and `screen`.

### Phase 4 : the ESP32

- Its messages : files, directories, the date and time, the version and the keyboard's mode. The ROMs are `esp:` files. `source/tests/esp32` checks 222 things, on the PC or the board.
- The storage has open modes, dates and 8.3 names, and says more about what went wrong. On the PC, names match in any case, as on the SD card, and can't leave the storage directory : a full path on the PC is no longer allowed.
- The boot ROM, `boot.bin` and `sysrom.bin` run, and BASIC's first screen shows.

### Phase 3 : the debugger and control.py

- The debugger shows the banks, `SYSCTRL`, the line, `VCTRL` and the interrupts. **F3** makes its memory dump a page of 16K, and **F4** and **F6** change which.
- `control.py`, for the board or the PC : files, the machine, registers, memory, ports, keys, hand controllers, pictures, speed, and running a test program.
- It works while the debugger is stopped too.

### Phase 2 : the machine

- Memory, ports, speeds, lines, interrupts and reset. `source/tests/machine` checks 104 things.
- ZEXDOC and ZEXALL pass, all 67 tests of each.

### Phase 1 : the framework

- The build system, PC runtime, display, USB, keyboard, gamepads, sound and storage, from the C65 emulator. The Z80 and its debugger, from PV-1000. **Scroll Lock** is the debugger's key.
- An empty machine starts on the PC and the board.
- `usb_keycodes.h` is written afresh : the C65's was somebody else's.
- Escape no longer closes the window on the PC, as programs use it.
- The ROMs are built in. `hardware.md` and `sources.md`.

### The start

- The plan (`plans.md`) is agreed, and the repository is started.
- `aistatus.md`, the state of the project, and this file.
