# To do

Outstanding work only. **When something is done, take it out of here**, and tick its box in `development/plans.md` if it has one. As of 25th December 2026.

## Before anything else

- **Seven files were staged, by somebody else, when this was written** : `aquarius_machine.c`, `aquarius_run.c`, and five of `aqvideo`'s. They are the same as older versions, so committing them would undo `7935776` (video writes queued) and `2df5cfc` (long frames in turbo). The owner has to say whether they are wanted.
- Then, in those files, `documents/hardware.md` is now `documents/development/hardware.md`.
- Then move the menu, settings and input from `components/aquarius` to `source/aquarius`, as the C128 has them. `aquarius_run.c` and `aquarius_machine.c` call the menu, so it had to wait.

- **Don't push this repository yet.** `sysrom.bin` and `sysrom_s2.bin`, in `documents/reference`, have Microsoft's copyright (`development/sources.md`), and are in the older commits too. The owner has to decide : take them out of the history, or show that they may be published.

## On the PC

- `esp32.py`, 1 of 222 : asking for a controller when none is there gives zeros, and the test wants "not found". It was so before the framework was changed. Find which is right.
- `myip.bas` with its real site, api.myip.com, which wasn't answering anyone.
- A real 64K cartridge. (There isn't one here.)

## On the board

**Only when the owner says that it can be used.**

- Upload the latest version. The C128's display, storage and other shared parts have only been compiled for it.
- The Z80's speed : where the time goes, then the frame loop around it, and the figures before and after in `limits.md`.
- `CONFIG_SPIRAM_XIP_FROM_PSRAM`, which the C128 uses, isn't turned on here. Try it, and keep it only if it measures faster.

## For the owner

- Listen to the sound.

## Later, if wanted

- MIDI, the cassette and printer, and the speed of the ESP32's link.
