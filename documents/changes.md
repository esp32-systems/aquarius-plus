# Changes

What has changed, newest first ; `git log` has the details.

## 23rd December 2026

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

- The plan (`plan.md`) is agreed, and the repository is started.
- `aistatus.md`, the state of the project, and this file.
