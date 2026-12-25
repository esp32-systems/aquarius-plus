# The Aquarius+ hardware

What the emulator emulates, from the FPGA source unless it says otherwise. `sources.md` says where each part came from. Numbers starting `$` are hexadecimal.

## Clocks and timing

| | |
| --- | --- |
| Master clock | 57.27272MHz |
| Z80 | 3.579545MHz ; turbo 7.159MHz ; "unlimited" turbo 28.636MHz |
| A `VLINE` line | Two VGA lines : 227.5 T-states, 455 in turbo, 1820 unlimited |
| A frame | 525 VGA lines, 59,718.75 T-states, 59.94 a second |

- `VLINE` counts 0 to 261, then a half line, 262. It reads 255 from line 255 on.
- Lines 0-239 are visible. The picture is lines 16-215.
- `$FD` reads 1 during lines 16-215, and 0 otherwise.
- There are two video timings. 704 x 480 has a border at the sides, 32 pixels each. 640 x 480 has none. Both have the border above and below.

## Memory

The Z80's 64K is four banks of 16K. Ports `$F0`-`$F3` choose what is in each.

| Bits | |
| --- | --- |
| 0-5 | The page |
| 6 | Overlay |
| 7 | Read only |

| Page | |
| --- | --- |
| 0-3 | The boot ROM, 256 bytes repeated |
| 16-19 | The cartridge port |
| 20 | Video RAM, 16K |
| 21 | Character RAM, 2K repeated |
| 32-63 | RAM, 512K |
| Others | Nothing : `$FF` |

- **Overlay** works in any bank. Offsets `$3000`-`$37FF` are the text and colour RAM, which can always be written. Offsets `$3800`-`$3FFF` are the page's, and can be written even if it is read only.
- **Read only** protects the RAM pages. It does not protect the text, video or character RAM.
- With overlay on page 20 or 21, writing `$3000`-`$37FF` writes both the text RAM and the page. Reading it reads the page.
- All four banks are 0 after a reset.

## Ports

Only the low 8 bits of the address are used. A port that isn't there reads `$FF`.

| Port | Read | Write |
| --- | --- | --- |
| `$E0` | VCTRL | VCTRL : 7 text page, 6 80 columns, 5 border remap, 4 text priority, 3 sprites, 2-1 graphics mode, 0 text on |
| `$E1` `$E2` | Tilemap scroll X | Low 8 bits, bit 8 |
| `$E3` | Tilemap scroll Y | The same |
| `$E4` | Sprite chosen | 0-63 |
| `$E5` `$E6` | Sprite X | Low 8 bits, bit 8 |
| `$E7` | Sprite Y | |
| `$E8` | Sprite tile, bits 0-7 | |
| `$E9` | Sprite attributes | 7 on, 6 priority, 5-4 palette, 3 16 high, 2 flip vertically, 1 flip horizontally, 0 tile bit 8 |
| `$EA` | Palette address | 7 bits : bit 0 is 0 for green and blue, 1 for red |
| `$EB` | Palette data | |
| `$EC` | VLINE | The DAC, 8 bits |
| `$ED` | VIRQLINE | The line for the line interrupt |
| `$EE` | IRQMASK | Bit 0 vertical blank, bit 1 line |
| `$EF` | IRQSTAT | A 1 clears that bit |
| `$F0`-`$F3` | Banks | |
| `$F4` | ESPCTRL : 0 data waiting, 1 can't take more, 2 start of message, 3 framing error, 4 overflow | Bit 7 starts a message, bits 3 and 4 clear the errors |
| `$F5` | ESPDATA | |
| `$F6` `$F7` | First AY : its data | Data, register number |
| `$F8` `$F9` | Second AY | The same |
| `$FA` | Keyboard buffer : the next key, 0 for none | Empties it |
| `$FB` | SYSCTRL : 7 warm start (the last reset was from `$FB` or the keyboard, not power on), then as written | 7 reset, 3 unlimited turbo, 2 turbo, 1 no AYs, 0 no extended ports |
| `$FC` | Cassette in (bit 0) | Cassette out, and the beeper (bit 0) |
| `$FD` | 1 during the picture | The CP/M bit, which does nothing |
| `$FE` | Printer | Printer |
| `$FF` | Keys : A8-A15 low choose the rows | (The scrambler, which isn't there) |

- `SYSCTRL` bit 0 hides `$E0`-`$F5`, `$F8` and `$F9`. Bit 1 hides `$F6`-`$F9`. `$FA`-`$FF` are always there.
- Unlimited turbo needs both bits 2 and 3.
- Reading an AY's register number port reads its data.

## Interrupts

- The vertical blank bit is set at the start of line 240, the line bit when `VLINE` becomes `VIRQLINE`.
- The Z80's INT is held as long as `IRQSTAT & IRQMASK` isn't 0.

## Video

### Text

- **40 columns** : the characters are at 0-999 of the text RAM, their colours at 1024-2023. `VCTRL` bit 7 chooses between two of these.
- **80 columns** : 2048 bytes of characters, and 2048 of colours. `VCTRL` bit 7 chooses which one the Z80 sees. The display changes to 80 columns at vertical blank, the Z80's view at once.
- A colour byte is the ink in the high 4 bits, the paper in the low 4. Text uses palette 0.
- The border is character 0. With border remap it is the last one, `$3FF` or `$7FF`.

### Graphics

| Mode | |
| --- | --- |
| 0 | None |
| 1 | Tilemap, 64 x 32, at the start of the video RAM, with scrolling |
| 2 | 320 x 200, 1 bit a pixel, 40 bytes a line. Colours for each 8 x 8 at `$2000` |
| 3 | 160 x 200, 4 bits a pixel, 80 bytes a line |

- **A tilemap entry** is 16 bits, low byte first : 0-8 the pattern, 9 flip horizontally, 10 flip vertically, 12-13 the palette, 14 priority.
- **A pattern** is 32 bytes, 8 x 8, 4 bits a pixel, the left pixel in the high bits. Tiles and sprites share them.
- **Bitmaps** use palette 1.
- In mode 0 the tilemap is still read, and each tile shows as its palette's colour 0.

### Sprites

- 64, 8 pixels wide, 8 or 16 high. There is no limit to how many are on a line.
- Y wraps at 256, X at 512, so one can be partly off the left or the top.
- They are drawn from 0 to 63, later ones over earlier.
- Colour 0 is transparent.
- A pixel of a tile or sprite with priority, which isn't colour 0, hides those of sprites without it.

### What is in front

- Normally graphics are in front of text, except where they are colour 0.
- With text priority, text is in front, except where it is colour 0.
- The border is the text's, or colour 0 if text is off.

### The palette

Four palettes of 16 colours, 4 bits each of red, green and blue. At reset all four are, from 0 : `111 F11 1F1 FF1 22E F1F 3CC FFF CCC 3BB C2C 419 FF7 2D4 B22 333`.

## Sound

- Two AY-3-8910s, counting at 3.579545MHz / 16.
- **Tones** : half a wave is the period + 1 counts. So a period of 0 is the fastest.
- **Noise** : a 17 bit shift register, shifted every second time its counter finishes.
- **Envelope** : a step when its counter reaches twice the period.
- **Volumes** : 0, 6, 9, 13, 19, 27, 39, 56, 80, 116, 166, 239, 344, 495, 712, 1023.
- **Mixing** : left is 2A + 2B + C, right is A + 2B + 2C, both chips. The DAC (x 16) and the beeper (x 1023) are in the middle.
- The first AY's ports A and B are the hand controllers. The second's read 0.

## Hand controllers

Each is 8 bits, 0 for pressed : bit 0 down, 1 right, 2 up, 3 left, and 4 for a diagonal. The six buttons each pull down their own bits : K1 bit 6, K2 bits 7 and 2, K3 bits 7 and 5, K4 bit 5, K5 bits 7 and 1, K6 bits 7 and 0.

## Keyboard

| Row | Bit 0 to bit 7 |
| --- | --- |
| 0 (A8) | `=` Backspace `:` Return `;` `.` Insert Delete |
| 1 | `-` `/` `0` P L `,` Up Right |
| 2 | `9` O K M N J Left Down |
| 3 | `8` I `7` U H B Home End |
| 4 | `6` Y G V C F PageUp PageDown |
| 5 | `5` T `4` R D X Pause PrintScreen |
| 6 | `3` E S Z Space A Menu Tab |
| 7 (A15) | `2` W `1` Q Shift Ctrl Alt Gui |

Escape is Ctrl and C together.

The keyboard buffer is separate : 15 characters, from the ESP32. If its mode has repeat on, a key repeats after 480ms, every 48ms. (The wiki says 250ms and 30 a second, but the ESP32's source has these.)

## The ESP32

A message starts with `$80` written to `$F4`, then a command and its arguments to `$F5`. The reply is read from `$F5`. Numbers are low byte first, names end with a zero. The first byte of most replies is 0, or an error.

| Command | Arguments | Reply |
| --- | --- | --- |
| `$01` RESET | | None |
| `$02` VERSION | | Text |
| `$03` GETDATETIME | type (0) | 0, `YYYYMMDDHHMMSS` |
| `$08` KEYMODE | mode : 0 on, 1 ASCII, 2 repeat | 0 |
| `$0C` GETMOUSE | | 0, x (16), y, buttons, wheel |
| `$0E` GETGAMECTRL | number | 0, left x y, right x y, triggers left right, buttons (16) |
| `$0F` GETMIDIDATA | size (16) | |
| `$10` OPEN | flags, name | File number |
| `$11` CLOSE | file | 0 |
| `$12` READ | file, size (16) | 0, size (16), data |
| `$13` WRITE | file, size (16), data | 0, size (16) |
| `$14` SEEK | file, offset (32) | 0 |
| `$15` TELL | file | 0, offset (32) |
| `$16` OPENDIR | name | Directory number |
| `$17` CLOSEDIR | directory | 0 |
| `$18` READDIR | directory | 0, date (16), time (16), attributes, size (32), name |
| `$19` DELETE | name | 0 |
| `$1A` RENAME | old name, new name | 0 |
| `$1B` MKDIR | name | 0 |
| `$1C` CHDIR | name | 0 |
| `$1D` STAT | name | 0, date (16), time (16), attributes, size (32) |
| `$1E` GETCWD | | 0, name |
| `$1F` CLOSEALL | | 0 |
| `$20` OPENDIR83 | name | Directory number, names 8.3 |
| `$21` READLINE | file, size (16) | 0, line |
| `$22` OPENDIREXT | flags, skip (16), name | Directory number |
| `$23` LSEEK | file, offset (32), from | 0, offset (32) |
| `$40` LOADFPGA | name | |

| Error | | Error | |
| --- | --- | --- | --- |
| -1 | Not found | -6 | Other |
| -2 | Too many open | -7 | No disk |
| -3 | Bad parameter | -8 | Not empty |
| -4 | End of file | -9 | Write protected |
| -5 | Exists | | |

- **OPEN's flags** : bits 0-1 are 0 read, 1 write, 2 both ; `$04` append, `$08` create, `$10` truncate, `$20` it must be new.
- **OPENDIREXT's flags** : `$01` always show directories, `$02` hidden files, `$04` `..`, `$08` 8.3 names.
- Attribute bit 0 is a directory.
- 10 files and 10 directories can be open.

OPEN also takes an address, and the flags are ignored but for HTTP's. 10 of each can be open, and STAT, SEEK, TELL, LSEEK and READLINE fail (-6).

- **`http://` and `https://`** : reading only, with flags 0. 404 is -1, anything else but 200 is -6, redirections included. A read can give 0 bytes at the end. The certificate is checked.
- **`tcp://host:port`** : IPv4. A name that can't be read is -3, and a host that isn't there -1. A read never waits : it gives what has come, perhaps nothing, and -4 once the other end has closed.
- **A difference** : if nobody is listening, the real one opens and then fails when it is read. This one fails at OPEN, with -6.
