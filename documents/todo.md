# To do

Outstanding work only. **When something is done, take it out of here**, and tick its box in `development/plans.md` if it has one. As of 25th December 2026.

## Before the first push

- **`sysrom.bin` and `sysrom_s2.bin` are in the older commits**, in `documents/reference`, and have Microsoft's copyright (`development/sources.md`). They aren't in the newest version. The owner has to say if they are to be taken out of the history, which changes every commit.

## On the PC

- `esp32.py`, 1 of 222 : asking for a controller when none is there gives zeros, and the test wants "not found". It was so before the framework was changed. Find which is right.
- `myip.bas` with its real site, api.myip.com, which wasn't answering anyone.
- A real 64K cartridge. (There isn't one here.)

## On the board

**Only when the owner says that it can be used.**

- The ROMs, which are now read from `/roms/aquarius/` on the SD card : starting with them, the list when one is missing, and `control.py roms`.
- Upload the latest version. The C128's display, storage and other shared parts have only been compiled for it.
- The Z80's speed : where the time goes, then the frame loop around it, and the figures before and after in `limits.md`.
- `CONFIG_SPIRAM_XIP_FROM_PSRAM`, which the C128 uses, isn't turned on here. Try it, and keep it only if it measures faster.

## For the owner

- Listen to the sound.

## Later, if wanted

- MIDI, the cassette and printer, and the speed of the ESP32's link.
