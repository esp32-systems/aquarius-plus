# Plan : Aquarius+ emulator, SDL3 and ESP32-P4-PC

**Status : agreed 23rd December 2026, and being built.** What was decided is in "Decisions", at the end.

An emulator of the Aquarius+ (https://github.com/fvdhoef/aquarius-plus, the hardware as at commit `e78f4c0`, 19th September 2026). It is a twin design, as the C65 emulator is : one set of library code, which runs in two places.

- **On the board** : the Olimex ESP32-P4-PC, with HDMI, a USB keyboard, mouse and gamepads, and the SD card.
- **On the PC** : the same code in an SDL3 window, the SD card being a directory. Only the hardware layer differs.

Both have the menu, the debugger and `control.py`.

## Ground rules

- **Only the owner's own code is copied**, from the projects in `/aux/claude`. Nobody else's is, even where a copy of it is in one of those projects. The Aquarius+ repository has its own emulator, FPGA source and ESP32 firmware : they are read for facts (registers, timing, message formats), and each fact used is listed in `documents/development/sources.md`.
- **The ROMs are data**, on the SD card : `../roms.md`. (They were built in until 25th December 2026.) See "The ROMs".
- **Where the sources disagree, the FPGA source wins**, because it is the machine. Then the ESP32 firmware, then the wiki, then the upstream emulator.
- **Accuracy** : a line at a time, as the C65 and PV-1000. The aim is that plusBASIC, the games and the demos on the Aquarius+ SD card run properly, at the right speed.
- **Style** : the boxed file header, `/** @brief */` comments, one component per chip, documents in short plain sentences. The layout is the C65's, as reorganised (`source/components`).

## What is being emulated

| Part | What it is |
| --- | --- |
| CPU | Z80 at 3.579545MHz ; turbo 7.16MHz ; "unlimited" turbo 28.64MHz |
| Memory | 512K RAM, in 16K pages, four banks. 16K video RAM, 2K character RAM, 4K text and colour RAM, 256 byte boot ROM |
| Video | 40 or 80 column text, 64 x 32 tilemap with scrolling, 320 x 200 1bpp and 160 x 200 4bpp bitmaps, 64 sprites, four palettes of 16 from 4096 colours |
| Sound | Two AY-3-8910s in stereo, an 8 bit DAC, the 1 bit cassette/beeper output |
| ESP32 | A message interface at `$F4`/`$F5` : files, directories, date and time, keyboard mode, mouse, game controller |
| Input | The Aquarius key matrix, a 16 entry keyboard buffer, two hand controllers |

**Not included** : the other FPGA cores (Aquarius32, aqms, Aqua-8), which are different computers ; the scrambled cartridge bus (cartridge images are handled by the boot ROM) ; Bluetooth ; the ESP32's own firmware, whose behaviour is emulated rather than its processor.

## What is reused

The C65 is the base, as the most recent. Its Z80, its debugger's Z80 side and its sound chip come from the older projects.

| Part | From | Changes |
| --- | --- | --- |
| Build system, SDL3 runtime | `c65-emulator` | Names only |
| `common`, `display`, `usb`, `hid`, `keyboard`, `sound`, `storage` | `c65-emulator` | `storage` and `hid` need extending (below) |
| `control`, `control.py` | `c65-emulator` : files, typing, the screen as text, memory, registers | The disk commands go. `bench` and `cores` added, from `old/pv-1000` |
| Debugger | `c65-emulator` (Scroll Lock, always there), with the Z80's registers and disassembly from `old/pv-1000` | The machine's lines |
| Menu | `c65-emulator` : `c65_diskmenu.c` | New contents |
| Lines sent to the display by core 1, unchanged ones skipped | `c65-emulator` : `vic3_output.c` | Adapted |
| Z80, `z80gen.py` | `old/pv-1000` : `library/z80` | None planned. It passes ZEXDOC and ZEXALL |
| AY-3-8910 | `old/intv4` : `ay8914` | A close relation : different register order and volume bits, and the counters below |

New : the video, the ESP32's messages and file system, and the machine (memory map, ports, frame loop, key mapping).

**What is in the C65 but isn't the owner's**

- **Adapted from xemu, so not used** : `c65_machine.c`, `c65_io.c`, `c65_keyboard.c`, `c65_fdc.c`, `c65_module.h`, `c65_module_local.h`, `vic3.c`, `vic3_module.h`, and all of `cpu4510`'s core, `cia` and `dma`. None is needed, but the adaptive turbo and frame skipping are in `c65_machine.c`, so they are written afresh here.
- **The LT8912B driver** (`display/src/lt8912b.c` and its header) is Espressif's, Apache 2.0. The board has no HDMI without it, so it is kept, with its licence.
- **The debugger's font** is from the Neo6502 firmware, MIT. It is kept too.
- TinyUSB and ESP-IDF are downloaded when building, as now, not copied in.

**What the reused parts lack**

- **Storage**
  - There are 8 handles for files and directories together. The ESP32 allows 10 of each.
  - There are no file dates, which directory listings return.
  - There are no open modes (append, create, truncate, exclusive).
  - On Linux, names must match case. The Aquarius+'s don't have to.
- **Gamepads** : only the D-pad and four buttons are read. The ESP32 also reports the sticks, triggers and shoulder buttons, and a hand controller has six buttons.

### The ROMs

The boot ROM, `boot.bin`, `default.chr`, `latin1b.chr`, `sysrom.bin` (plusBASIC), `sysrom_s2.bin` (the original BASIC) and `ptplay.bin` are kept in `documents/reference/` and made into C arrays by `bin2c.py`, as the C65's ROM is. The `esp:` files are served from these. A `sysrom.bin` on the SD card is used instead of the built in one, because `boot.bin` looks there first.

## Layout

```
Makefile                      top level : build, clean, emulators
source/aquarius/              the application : main.c, help.txt, Makefile, CMakeLists.txt
source/components/
    common display usb hid keyboard sound storage control       from the C65
    z80/                      from PV-1000 : core, generated files ; and the debugger
    ay8910/                   adapted from intv4's ay8914
    aqvideo/                  NEW : text, tiles, bitmaps, sprites, palette
    esp/                      NEW : the messages, the file systems, date, mouse, controllers
    aquarius/                 NEW : memory, ports, frame loop, keyboard, menu, typing
source/runtime/               the PC's hardware layer ; runtime/storage is its SD card
source/environment/           the build system, board and PC
source/scripts/               control.py, bin2c.py, z80gen.py
source/tests/                 test applications
run/                          scripts to run the PC version
documents/                    see /aux/systems/common/reference.md, section 9
```

A new component goes in both `source/components/CMakeLists.txt` and `source/runtime/CMakeLists.txt`.

## The hardware, as the design needs it

These are from the FPGA source. They go into `documents/development/hardware.md`, in full, in phase 1.

### Timing

- A `VLINE` line is two VGA lines : 227.5 T-states at normal speed, 455 in turbo, 1820 unlimited. The loop alternates 227 and 228.
- A frame is 525 VGA lines : lines 0-261, and a half line 262. That is 59,718.75 T-states, at 59.94Hz.
- Lines 0-239 are visible, and 16-215 are the 200 line picture. Vertical blank starts at line 240. `VLINE` reads 255 from line 255 on.
- `$FD` reads 1 during lines 16-215, and 0 otherwise.
- Interrupts : line (when `VLINE` becomes `VIRQLINE`) and vertical blank. Both set bits in `IRQSTAT`, which are cleared by writing 1 to them. The Z80's INT is a level : `IRQSTAT & IRQMASK`.

### Memory

- `$F0`-`$F3` choose each bank's page : bits 0-5 the page, bit 6 overlay, bit 7 read only.
- Pages 0-3 are the boot ROM, 256 bytes repeated. 16-19 are the cartridge port, 20 the video RAM, 21 the character RAM (2K, repeated), 32-63 the RAM. Others read `$FF`.
- Overlay, in **any** bank : offsets `$3000`-`$37FF` are the text and colour RAM, and `$3800`-`$3FFF` can be written even if the bank is read only.
- Read only protects RAM. It does not protect the text, video or character RAM.
- All four banks reset to 0. (The wiki and the upstream emulator say `$C0`, 33, 34, 19 ; that is how the boot code or older hardware leaves them.)
- The CP/M bit (`$FD` bit 0) can be written but does nothing in the FPGA.

The CPU's view is a table of 32 pointers, one for each 2K, for reading, and another for writing. They are rebuilt when a bank register changes, so an ordinary access is one lookup.

### Video

- 40 column text has two pages (`VCTRL` bit 7). In 80 columns, bit 7 instead selects whether the CPU sees the characters or the colours. The 80 column setting takes effect at vertical blank ; the CPU's view changes at once.
- The border is character 0, or the last one if the "remap border" bit is set.
- Each line : tiles or bitmap first, then the sprites 0 to 63, later ones over earlier. A priority pixel (of a tile, or an earlier sprite) stays in front unless the sprite has priority too. The FPGA has time for all 64 sprites on a line, so there is no limit to emulate.
- Text goes behind the graphics, or in front with `VCTRL` bit 4. Colour 0 is the transparent one.
- With graphics off and text off, the FPGA still reads the tilemap, and shows colour 0 of each tile's palette. This is cheap to do exactly.

### Sound

- The FPGA's AY counters aren't quite a real AY's : a half wave lasts period + 1 ticks (3.58MHz / 16), and period 0 is the shortest, not 4096. intv4's code does it the other way, so these change.
- Left is 2A + 2B + C, right is A + 2B + 2C, for both chips. The DAC and the beeper are in the middle.
- Port A and B of the first AY are the hand controllers.
- The DAC is written directly by the CPU, so its writes are recorded with their time, as PV-1000 does for its sound. A sample a line would not be good enough.

### Starting up

1. The boot ROM resets the ESP32 and loads `esp:boot.bin` through it.
2. `boot.bin` loads the character set, looks for a cartridge, then loads `sysrom.bin` from the SD card, or `esp:sysrom.bin` (plusBASIC, 64K) if there isn't one.
3. With a cartridge image, `esp:sysrom_s2.bin` (the original 8K BASIC) is loaded instead.

So **the ESP32's file interface has to work before anything can be seen**, which decides the order of the phases.

### The ESP32

- 28 commands (`$01`-`$23` with gaps, and `$40`). The Z80 writes `$80` to `$F4` to start one, then its bytes to `$F5`. The reply is read from `$F5` while bit 0 of `$F4` is 1.
- Commands complete at once, and the reply waits in a 64K buffer. The real link's 3.58Mbaud is not imitated at first.
- Paths : the SD card, `esp:` (built in files), `http://`, `https://` and `tcp://` (phase 10). Each has a current directory, `..`, wildcards in directory listings, and 8.3 names on request.
- The wiki gives `LSEEK`'s code as `$14` in one table ; it is `$23`.
- `LOADFPGA` returns an error, as there are no other cores.

## The board

- **The two cores** : core 0 runs the Z80, the machine and the ESP32's messages. Core 1 draws lines, copies them to the display, makes the sound and looks after USB.
- **Memory** : 512K of RAM won't fit beside everything else in the chip's 768K, so it goes in PSRAM, through the cache. The video, character and text RAM, the tables and the Z80 state stay in internal RAM.
- **The display** : the board's HDMI is always 1280 x 720. The Aquarius+ has two VGA timings, chosen in its menu, and both are done here :

  | Aquarius+ timing | Lines and pixels | On the HDMI display |
  | --- | --- | --- |
  | 640 x 480 (used here) | The 640 x 200 picture, with a border above and below | 960 x 720, exactly 4:3 |
  | 704 x 480 (a real one's default) | The same picture, with a border at the sides too | 1056 x 720 |

  Both use the C65's scaling, 1.5 across and 3 down, so the 640 x 200 picture is 960 x 600 in each. A 320 x 200 pixel is exactly 3 x 3, and an 80 column pixel is alternately 1 and 2 wide.
- **Speed** : this is the main risk. PV-1000 flat out runs about 13 million T-states a second on core 0 (590 frames of about 22,300), with the drawing already on core 1.
  - Normal speed, 3.58MHz : comfortable.
  - Turbo, 7.16MHz : should fit.
  - Unlimited, 28.6MHz : not expected to be reached. It will run as fast as there is time for, as the C65's `POKE 0,65` does, and drop drawn frames before slowing down. The PC will reach it easily.

## Keys

The same as the C65's. F1-F16 are left alone, because plusBASIC uses them.

| Key | |
| --- | --- |
| Print Screen | The menu |
| Scroll Lock | The debugger |
| Ctrl-Escape | Reset, as on a real Aquarius+ |

These three are the only keys taken while the machine runs. Print Screen is also a key in the Aquarius+'s matrix (row 5, bit 7), so programs here never see it pressed. That goes in `limits.md`. On a real Aquarius+ the menu is Ctrl-Tab, which does nothing special here.

## Phases

Each phase ends with it working on the PC **and** built for the board, and from phase 5 on, tried on the board. Each part has a tickbox, which is ticked here **as soon as that part is finished and checked**, before the next is started : they are not saved up and ticked together. A part that is only partly working stays unticked, with a note. `aistatus.md` is updated at the end of each phase.

### 1. Framework

- [x] The C65's framework copied and renamed, without its machine, each file checked to be the owner's.
- [x] The Z80 brought in from PV-1000.
- [x] The ROMs in `documents/reference/`, and built in.
- [x] `hardware.md`, in full, from the facts above.
- [x] `sources.md` : where each fact came from.
- [x] **Done when** an empty machine opens a window on the PC,
- [x] and starts on the board.

### 2. The machine : Z80, memory and ports

- [x] The page tables and bank registers. *(1K, not 2K : in 40 columns the two halves of the text RAM are 1K each.)*
- [x] Overlay and read only.
- [x] Every port `$E0`-`$FF` decoded, with `SYSCTRL`'s disable bits.
- [x] The three CPU speeds.
- [x] Cold and warm reset.
- [x] The frame loop, `VLINE` and `$FD`.
- [x] The line and vertical blank interrupts.
- [x] **Done when** a test program checks each memory and interrupt rule above, assembled with `z80asm` and run with `-headless`,
- [x] and ZEXDOC and ZEXALL have been run once more in this build.

### 3. The debugger and control.py

They come early because they are how everything after is tested.

- [x] **Debugger** : registers, disassembly, memory, step, step over, breakpoint, reset.
- [x] **Debugger** : its machine lines, showing the four banks, `SYSCTRL`, `VCTRL`, the line and the interrupts.
- [x] **Debugger** : showing video RAM and any RAM page, not only what the Z80 sees.
- [x] **control.py**, over the board's USB-C port or TCP port 6565 (`-control`) :
  - [x] files : `ls`, `get`, `put`, `rm`, `mv`, `mkdir`
  - [x] machine : `reset`, `pause`, `resume`, `run <frames>`, `speed`
  - [x] state : `regs`, `peek`, `poke` (as the Z80 sees it, or a page), `ports`
  - [x] use : `joy`, `key`, `load`
  - [x] testing : `shot`, `test`, `bench`, `cores`
- [x] **Command line** : `-storage`, `-speed`, `-headless`, `-frames`, `-screenshot`, `-control`, `-debug`. *(`-type` and `-run` are in phase 5, as they need BASIC.)*
- [x] **Done when** the test program of phase 2 can be loaded, run and checked from `control.py`. `type` and `screen` come in phase 5, when there is something to type into.

### 4. The ESP32 : messages and files

- [x] The message handler, taking a byte at a time, and the reply buffer.
- [x] The storage component extended : 10 files and 10 directories, dates, open modes, any case of name.
- [x] The file commands, with their exact replies and error codes.
- [x] The directory commands, with wildcards and 8.3 names.
- [x] Delete, rename, make directory, change directory, status.
- [x] The `esp:` files, from the built in ROMs.
- [x] Date and time, version, keyboard mode. Mouse and controller answer "not found" for now.
- [x] **Done when** a test calls every file command, including the error cases, on the PC,
- [x] and on the board,
- [x] and the boot ROM loads `boot.bin`, and that loads `sysrom.bin` (seen with the debugger).

### 5. Text and the keyboard : BASIC starts

- [x] 40 column text, both pages, and the border.
- [x] 80 column text.
- [x] The palette.
- [x] The key matrix (8 x 8, by position).
- [x] The keyboard buffer (by character, with auto repeat). It is separate from the matrix, and programs use either.
- [x] The command line's `-type` and `-run`.
- [x] `control.py`'s `type`, and `screen` (as text, 40 or 80 columns).
- [x] **Done when** plusBASIC starts, a typed program runs, and `DIR`, `LOAD`, `SAVE` and `CD` work, on the PC,
- [x] and on the board. This is the first real milestone.

### 6. Graphics

- [x] The tilemap, with scrolling and flips.
- [x] The 1bpp bitmap.
- [x] The 4bpp bitmap.
- [x] Sprites : 8 and 16 high, flips, partly off the left.
- [x] Priority, between tiles, sprites and text in front or behind.
- [x] On the board, a line is drawn on core 1 from a copy of its registers. Video RAM can change meanwhile, so what it needs is copied, or the drawing is kept within the line : to be decided by measuring.
- [x] **Done when** a test program for each mode and each priority case matches pictures worked out by hand from the rules above, and the graphics demos look right.

### 7. Sound

- [x] The AY component, adapted from intv4's.
- [x] The DAC and the beeper, with timed writes.
- [x] The stereo mix, and mono on the board.
- [x] **Done when** measured frequencies are right to 0.1%, and all 16 envelope shapes are checked,
- [x] and the PT3 music and the sampled sounds (Gauntlet, DrumSamples) play properly.

### 8. Controllers and the mouse

- [x] Hand controllers from gamepads, or from the keyboard if chosen : the 8 directions the Aquarius software uses, and six buttons.
- [x] The gamepad component extended to sticks, triggers and shoulders, for `GETGAMECTRL`.
- [x] `GETMOUSE` : 0-319 by 0-199, buttons and wheel.
- [x] **Done when** JetPac or another game plays with a pad, and the `mouse.bas` demo works.
- [x] A program that shows every key, the mouse and the pads as they are used (`source/tests/input/inputtest.asm`), running on the board.
- [x] The real keyboard, mouse and pad tried with it, on the board.

### 9. The menu

- [x] The menu itself, on Print Screen, with warm and cold reset.
- [x] Speed : normal, always 7.16MHz, or turbo (flat out).
- [x] Input : keyboard as hand controller, mouse sensitivity.
- [x] Skip the start screen.
- [x] The video timing, 640 x 480 (what it starts in) or 704 x 480.
- [x] A text screenshot.
- [x] Settings are kept in a file on the storage.
- [x] A cartridge image is put on page 19, where `boot.bin` looks for it.

### 10. Networking

The ESP32 opens `http://`, `https://` and `tcp://` addresses as if they were files, so programs use the same `OPEN`, `READ`, `WRITE` and `CLOSE`. The board has no WiFi : it uses its Ethernet socket (100Mb, IP101), which none of the projects here has used before.

The rules, from the firmware :

- **HTTP** is reading only. 404 is "not found", any other status but 200 is "other error". There is no seek, and writing fails.
- **TCP** is `tcp://host:port`, IPv4. Reading never waits : it returns what has arrived, perhaps nothing, and "end of file" once the other end closes. Connecting gives up after 5 seconds.
- Up to 10 of each can be open.

The parts :

- [x] Requests done away from the machine, in a thread on the PC and a task on core 1 on the board, so a slow server doesn't stop the emulator. The Z80 sees the reply arrive late, as on a real one.
- [x] `tcp://` on the PC, with sockets.
- [x] `http://` and `https://` on the PC, with the system's libcurl. If it isn't there when building, they return an error.
- [x] The board's Ethernet : started, an address from DHCP, the cable in or out, all without delaying the start.
- [x] `tcp://` on the board.
- [x] `http://` and `https://` on the board, with ESP-IDF's client and its certificates.
- [x] The board's clock set from the network, as the real ESP32 does, for `GETDATETIME` and file dates.
- [x] The menu shows the network's state and address, and can turn it off.
- [x] **Done when** a test against a small local server covers every reply and error case, on the PC,
- [x] and on the board,
- [x] and `telnet.aqx` and the ISS-Map demo work,
- [ ] and `myip.bas`. (It works with a local server that answers as its site did. The site itself, api.myip.com, wasn't answering anyone on 23rd December 2026 : try it again.)

### 11. Speed on the board

- [x] Measured with `bench` and `cores` in BASIC, a tile game, a sprite game and unlimited turbo.
- [x] Code and tables in internal RAM. (The video's, the sound's and the Z80's tables are. The Z80's code was tried there, and was no faster than from the cache.)
- [x] Unchanged lines not redrawn.
- [x] Frames skipped to keep up, and unlimited turbo adjusting itself.
- [x] The working pages of RAM, if the measurements show it is needed. (It isn't : with twice the cache it is no faster.)
- [x] **Done when** normal speed and 7.16MHz turbo hold 59.94 frames a second with the graphics demos, and unlimited turbo's measured speed is in `limits.md`.

### 12. Compatibility

Run what is on the Aquarius+'s SD card, with screenshots, on the PC, then a selection on the board.

- [x] plusBASIC demo : Sprites
- [x] plusBASIC demo : Mouse
- [x] plusBASIC demo : Mandelbrot
- [x] plusBASIC demo : Bitmaps (`Bitmaps2` works. `Bitmaps` is for an older plusBASIC, and v0.71p gives it an error.)
- [x] plusBASIC demo : CharMaps
- [x] plusBASIC demo : ISS-Map
- [x] plusBASIC demo : Horoscope (v0.71p's `GET SCREEN` crashes, on any machine : see `aistatus.md`. As far as that, it works.)
- [x] plusBASIC demo : Gauntlet
- [x] plusBASIC demo : RGB-Kingdom
- [x] Machine code (`.aqx`) : Tetris
- [x] Machine code (`.aqx`) : AQcadia
- [x] Machine code (`.aqx`) : The Valley
- [x] Games : JetPac
- [x] Games : Inufuto's
- [x] Games : Templeman's
- [x] Games : Spriteworx's
- [x] Original cartridge (`.rom`) : Treader
- [x] Original cartridge (`.rom`) : Asterion
- [x] Original cartridge (`.rom`) : Turmoil 2022
- [x] Original cartridge (`.rom`) : Arabic
- [x] The 64K cartridge ROMs : all four pages (16 to 19) are right. (Tested with one made for it, `menu.py`'s `cartridges`.)
- [ ] A real 64K cartridge starts and runs. (There are none on the SD card, or in `/aux/claude` : one is needed.)
- [x] Aquarius DevStudio
- [x] CP/M, with Turbo Pascal and Zork
- [x] On the board : a selection of these

Where something looks wrong, check the FPGA source first. The upstream emulator can be run beside it for comparison, but it is not the reference : it differs from the FPGA in the reset banks and in what read only protects.

### 13. Documents

Written as the work goes, each ticked when it matches the finished emulator.

- [x] `README.md`
- [x] `usage.md`
- [x] `limits.md`
- [x] `components/*.md`
- [x] `scripts/*.md`
- [x] `aistatus.md`

### 14. CPU speed

Try to make the Z80 faster, once everything works. ZEXALL and the machine's tests must still pass after each change, and a change that doesn't measure faster on the board is taken out.

- [x] A benchmark for the Z80 alone : arithmetic, memory, block moves, calls, and ports, at flat out.
- [ ] Where the time goes, measured.
- [x] Reading instructions and memory.
- [x] The commonest instructions, and how they are chosen.
- [x] The flags.
- [ ] The frame loop around the Z80 : lines, interrupts and counting cycles.
- [ ] **Done when** the speed before and after is in `limits.md`, and nothing more that is worth it is left.

Measured before starting, flat out on the board : BASIC's first screen 21MHz, AQcadia 17MHz, Tetris 10.5MHz (find out why it is the slowest).

### Later, if wanted

- [ ] The cassette.
- MIDI input and the serial printer aren't wanted (the owner, 25th December 2026).
- [ ] The real speed of the ESP32's link, if any program turns out to need it.

## Risks

- **Unlimited turbo on the board** will fall short, and something may depend on it. `boot.bin` uses only 7.16MHz turbo. plusBASIC uses unlimited while it starts, where being slower only means a longer wait, and programs can turn it on themselves.
- **RAM in PSRAM** is slower, and the frame buffer shares it. Programs that move between many pages will show it worst. Phase 5 gives the first measurement, early enough to change the design.
- **Changes in the middle of a line** won't show until the next, and an instruction can overrun a line. At normal speed a line is only about 30 instructions, so split screens may be a line out.
- **File system details** (dates, 8.3 names, the order of directories, error codes) are where plusBASIC is most likely to differ. That is why phase 4 tests them on their own.
- **The board's Ethernet** is new to these projects. It takes memory and time on core 1, and `https://` needs a good deal of internal RAM, so phase 11 measures with it running. GPIO35 is shared between the Ethernet and the BOOT button.
- **Power over Ethernet** : the board's manual warns that connecting USB while it is powered that way will do damage. `usage.md` must say so.
- **The upstream project is still changing**. This plan is for the version named at the top ; a later `sysrom.bin` may expect later hardware.

## Decisions

Made :

- The ROMs can be used. They aren't built in : `../roms.md`.
- Only the owner's own code is copied in.
- The C65 is the base.
- Scroll Lock is the debugger, Print Screen the menu.
- The LT8912B driver (Espressif, Apache 2.0) and the debugger's font (Neo6502, MIT) are kept, with their licences, though they aren't the owner's.
- Networking is a phase of its own, phase 10.
- The display starts in the 640 x 480 timing (960 x 720 on the HDMI display). 704 x 480 is in the menu.

Nothing is left to be answered.
