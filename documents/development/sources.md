# Sources

Where the facts in `hardware.md`, and the behaviour emulated, came from. No code was copied from any of these : they were read to find out what the machine does.

The Aquarius+ is by Frank van den Hoef and others : https://github.com/fvdhoef/aquarius-plus, read at commit `e78f4c0`, 19th September 2026. Where the sources disagree, the first in this list is followed.

| Source | What was taken from it |
| --- | --- |
| `System/fpga_cores/aqplus/src` (the FPGA) | Clocks, line and frame timing, memory pages, ports, interrupts, text, graphics, sprites, priority, the default palette, key matrix scanning, mixing |
| `System/fpga_cores` : the AY-3-8910 | Counters, noise, envelope, volumes |
| `System/esp32/main` (the ESP32's firmware) | The commands, their replies and errors, paths, flags, HTTP and TCP, the keyboard buffer's codes and repeat, the hand controllers' bits, the mouse |
| The project's wiki | Register names, the keyboard buffer, plusBASIC |
| `System/rom_src/boot` | How it starts up |

Where the wiki and the upstream emulator differ from the FPGA :

- The banks are 0 after a reset. The wiki gives the values the boot code leaves.
- Read only does not protect the text, video or character RAM.
- `LSEEK` is command `$23`. One of the wiki's tables says `$14`.

## The ROMs

From the same commit, unchanged. They were in `documents/reference` until 25th December 2026, and were then taken out of the history as well. `../roms.md` says where they go now.

| File | |
| --- | --- |
| `fpgarom.bin` | The boot ROM in the FPGA, 256 bytes |
| `boot.bin` | The second stage, which loads the others |
| `sysrom.bin` | plusBASIC |
| `sysrom_s2.bin` | The original Aquarius BASIC |
| `default.chr` `latin1b.chr` | Character sets |
| `ptplay.bin` | The music player plusBASIC uses |

### May they be published?

Checked on 25th December 2026. **Not all of them, as far as can be shown.**

- The upstream repository is MIT, "Copyright (c) 2024 Frank van den Hoef". That covers its authors' own work, if its notice is kept with it.
- **`sysrom_s2.bin` says "Copyright 1982 by Microsoft Inc. S2", and `sysrom.bin` "Copyright 1982 by Microsoft Inc. S3".** plusBASIC is built on Microsoft's BASIC. No permission from Microsoft was found, and an MIT licence from somebody else can't give it.
- plusBASIC's own repository, https://github.com/RevCurtisP/AquariusPlus, has no licence.
- `default.chr` may be the original Aquarius's characters : not checked.

## The Z80

`shared/parts/z80` (but not its debugger) and `z80gen.py` are from `spectrum-next` at `eda2652`, with 1K pages from `commodore-128` at `77417cb`, since 25th December 2026. It started as this project's, and reads its code through a pointer, which made the Next a third faster at 28MHz. The Z80N's own instructions are left out. It passes ZEXDOC, ZEXALL and `tests/machine`.

## Code from elsewhere

Everything else is the owner's, from other projects, except :

| | |
| --- | --- |
| `source/shared/systems/display/src/lt8912b.c`, `esp_lcd_lt8912b.h` | Espressif's HDMI bridge driver, Apache 2.0 (`LICENSE.lt8912b`) |
| `source/shared/parts/z80/debugger/debugger_font.c` | The font, from the Neo6502 firmware, MIT |
| TinyUSB, ESP-IDF, esp_codec_dev | Downloaded when building, not kept here |

## Other documents

- Zilog's Z80 CPU User Manual, and "The Undocumented Z80 Documented" by Sean Young : the Z80.
- USB HID Usage Tables : `usb_keycodes.h`.
- Olimex's ESP32-P4-PC manual and demos : the board.

## The licence

**MIT** (`LICENSE`), with the parts by others in `NOTICE`. On 25th December 2026 the code was compared with xemu's own source, as some of the C128's is from it : there is none here.
