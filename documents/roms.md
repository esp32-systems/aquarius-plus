# ROMs

The Aquarius+ needs seven. None is in the repository, or built in.

## Where they go

**`/systems/roms/aquarius-plus/` on the SD card**, each as a file of its own, with the name it has below. Download them, make the two directories, and put them there. There is nothing to build or join.

- If any is missing, or is the wrong size, the display lists it. It starts by itself when they are all there.
- Or fetch them on the PC (below), and send them to a board that is running, even one that is waiting for them : `python3 source/scripts/control.py roms`.
- **On the PC** the "SD card" is the `-storage` directory, so it is `systems/roms/aquarius-plus/` in that. If they aren't there, `build/roms/aquarius-plus/`, beside the program, is looked in. That is where `getroms.py` puts them.

## What is needed

| File | Bytes | What it is | SHA-256 |
| --- | --- | --- | --- |
| `fpgarom.bin` | 256 | The boot ROM in the FPGA | `be0cb50e73ad10d3ac16bc238b1a463987178de363d4ce3c63e1a47ad8cffefb` |
| `boot.bin` | 739 | The second stage | `adb19b57b5ba62829dad4b17be22cb20c6378c7b29aec51609b5e4f3baab4591` |
| `sysrom.bin` | 65536 | plusBASIC v0.71p | `0a42821a91590c9c352c7a92d4e18e33e2dbff678d8064ebf18e4f0e5855a2e3` |
| `sysrom_s2.bin` | 8192 | The original BASIC, for cartridges | `277b2655a0599861302e6ec86b027c65a29e284fe7aadc296c4570498ab0e249` |
| `default.chr` | 2048 | Characters | `0bf4b08b4514f2c437d6f00e13499b6dab0e771c937ea2675df3ec52c8d9f29e` |
| `latin1b.chr` | 2048 | Characters | `806ddffedf1600899a06758d6b3b654a3964d899c8f1e0001d663bee744d38cd` |
| `ptplay.bin` | 1792 | The music player | `ba8a19525893419d050c6c99410b2a6878cee5a04da38fe563d7fb99d1feba11` |

## Getting them

From the Aquarius+'s own project, https://github.com/fvdhoef/aquarius-plus, at commit `e78f4c0` :

```
python3 source/scripts/getroms.py
```

That puts them in `build/roms/aquarius-plus`. It needs the network. It checks every one, and writes nothing if any is wrong. They were compared with those this was made with on 25th December 2026, and are identical. By hand :

- `default.chr`, `latin1b.chr` and `sysrom_s2.bin` are in `System/rom_src/assets`, as they are.
- `boot.bin`, `sysrom.bin` and `ptplay.bin` are only in `System/rom_src/romfs.bin`, which is compressed (XZ, with a list at the start). They can't just be downloaded, so there is a script.
- `fpgarom.bin` is the bytes in `System/fpga_cores/aqplus/src/rom.v`.

A newer version of that project may have a newer plusBASIC, which won't match, and may expect newer hardware.

## May they be published?

Not `sysrom.bin` or `sysrom_s2.bin`, as far as can be shown : both have Microsoft's copyright notice. See `development/sources.md`.

## Checking

```
sha256sum <file>
```
