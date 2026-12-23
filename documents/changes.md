# Changes

What has changed, newest first ; `git log` has the details.

## 23rd December 2026

### Phase 1 : the framework

- The build system, PC runtime, display, USB, keyboard, gamepads, sound and storage, from the C65 emulator. The Z80 and its debugger, from PV-1000. **Scroll Lock** is the debugger's key.
- An empty machine starts on the PC and the board.
- `usb_keycodes.h` is written afresh : the C65's was somebody else's.
- Escape no longer closes the window on the PC, as programs use it.
- The ROMs are built in. `hardware.md` and `sources.md`.

### The start

- The plan (`plan.md`) is agreed, and the repository is started.
- `aistatus.md`, the state of the project, and this file.
