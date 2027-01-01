# Getting Started

This emulates the Aquarius+. It starts in plusBASIC, from the Aquarius+'s own ROMs.

There are two ways to run it, which behave the same :

- **The board** : the Olimex ESP32-P4-PC, with an HDMI monitor, a USB keyboard and an SD card. A mouse, gamepads and a network cable are optional.
- **The PC** : the same emulator in a window. It has only been tried on Linux.

What is different from a real one is in `limits.md`.

## What you need

- **The Aquarius+'s ROMs**, which aren't included. `python3 source/scripts/getroms.py` gets them for the PC. On the board they go in `/systems/roms/aquarius-plus/` on the SD card. See `roms.md`.
- For the PC : make, CMake, a C compiler, Python 3, SDL3's development files, and libcurl's. (Without libcurl, `http://` addresses give an error.)
- For the board : PlatformIO. The first build downloads ESP-IDF, a few GB. `make serial` needs picocom.
- For `control.py` with the board : pyserial (`pip install pyserial`).
- The Aquarius+'s SD card, for its demos and games : the `EndUser/sdcard` directory of https://github.com/fvdhoef/aquarius-plus. plusBASIC works without it.

## Running it on the PC

```
make -C source/aquarius run                     build it, and run it
make -C source/aquarius run ARGS="-debug"       with options
```

Its SD card is the directory `source/runtime/storage` : copy the SD card's files there. Built, it is `build/aquarius`, which can be run from anywhere :

```
build/aquarius -storage mycard
```

| Option | Does |
| --- | --- |
| `<file>` | Start this file, from anywhere on the PC. It can be before or after the options |
| `-start <file>` | Start one that is on the storage |
| `-storage <dir>` | The directory used as the SD card : the current one if not given |
| `-speed <n>` | Run at n times the speed, 1 to 16 ; 0 is Turbo |
| `-type <text>` | Type text, as programs want keys. `\n` is RETURN |
| `-run <file>` | Type RUN "file" |
| `-debug` | Start in the debugger |
| `-control` | Let `control.py` control it, on TCP port 6565 (this computer only) |
| `-headless` | No window or sound |
| `-frames <n>` | Close after n frames |
| `-screenshot <file>` | Save the picture when it closes, as a PPM file |
| `-wav <file>` | Record the sound instead of playing it |
| `-test <file>` | Run a test program instead of the ROMs |

## Running it on the board

1. Put a FAT32 SD card in the board, with the Aquarius+'s files on it. It starts without one, but there will be no files.
2. Plug in the monitor, the keyboard, and a network cable if you want one.
3. Connect the board's USB-C socket to the PC, and :

```
make -C source/aquarius upload
```

It takes about half a minute, or longer the first time. The port is `/dev/ttyACM0` ; `SERIAL_PORT` in `source/environment/common.linux.make` changes it.

**If the board is powered through its Ethernet socket (PoE), do not connect its USB-C socket to a computer.** Olimex's manual warns that this will damage the board or the computer.

## Using it

```
DIR                             what is on the card
CD "/JetPac"                    go into a directory : / is /software/aquarius-plus on the board's card, and the whole storage on the PC
RUN "Jetpac.baq"                load and run : BASIC, .aqx programs and .rom cartridges
SAVE "MINE.BAS"                 save the program
LOAD "http://address/file"      from the network
```

### Special keys

| Key | Does |
| --- | --- |
| Ctrl-F11 | The menu |
| Scroll Lock | The debugger |
| Ctrl + Escape | Resets it |
| Ctrl + F12 | Turbo, on or off |
| Escape | Ctrl + C, which stops a BASIC program |

The rest are the Aquarius+'s own, on a US keyboard.

### The menu

Ctrl-F11 opens it, and the Aquarius+ stops while it is open. The cursor keys move and change, Return chooses, and Escape closes it.

| Item | Does |
| --- | --- |
| Reset | As the reset key does : memory is kept |
| Reset, clearing memory | As turning it off and on does |
| Speed | Normal ; 7.16MHz, whatever the program asks for ; or Turbo, as fast as it will go |
| Video | 640 x 480, or 704 x 480, which shows more of the border |
| Skip first screen | Go straight to BASIC. Off, it stops at "Press RETURN key to start" |
| Hand control by keys | The cursor keys are the first hand controller's disc. Insert, Home, Page Up, Delete, End and Page Down are its K1 to K6 |
| Mouse speed | How much the mouse's movement is divided by |
| Network | Its address, or what is wrong. Return turns it off or on |
| Time zone | For the clock, which the board sets from the network |
| Run a program | Choose a `.baq`, `.aqx` or `.bas` file. The Aquarius+ is turned off and on, and it is run in its own directory. It starts looking in `/software/aquarius-plus`, and a letter goes to the first name that starts with it |
| Tape | Choose a `.caq` file, or none. Then `CLOAD`, and RETURN when it says to press PLAY. `CSAVE "NAME"` adds to the tape, or makes `NAME.caq` if there is none in |
| Rewind it | How far along the tape is. RETURN goes back to its start |
| Tapes load | Fast (flat out while a tape is read), or at the real speed |
| Cartridge | Choose a `.rom` or `.bin` file, or none. The Aquarius+ starts again with it |
| Save the text screen | As `screenshot.scr`, which `LOAD SCREEN` reads |

The settings are kept in `/software/aquarius-plus/aquarius.cfg` on the card, or `aquarius.cfg` on the PC. The cartridge isn't.

### Gamepads and the mouse

The first two USB gamepads are the two hand controllers : the stick or D-pad is the disc, and A, B, X, Y and the shoulder buttons are K1 to K6. Programs can also read the whole gamepad, and the mouse.

`inputtest.aqx`, made by `make -C source/tests/input`, shows every key, the mouse and the gamepads as they are used.

### The network

`http://`, `https://` and `tcp://` addresses work wherever a program opens a file. The board uses its Ethernet socket, and gets its address from DHCP. The PC uses its own network.

### CP/M

`RUN "/cpm/gocpm.aqx"` starts it. It has one drive, A, which is always `/cpm/disk-a.dsk` : to use another disk, copy it to that name.

## The debugger

**Scroll Lock** stops the Aquarius+ and shows it, on the board and the PC. It has the registers, the code, the banks and video registers, and memory.

| Key | Does |
| --- | --- |
| Scroll Lock, F5 or Escape | Run |
| F7 | Step one instruction |
| F8 | Step over a CALL, RST, DJNZ or repeating instruction |
| F9 | The breakpoint, at the top of the code shown ; again, none |
| F2 | Show the code at the PC again |
| 0-9 A-F | Type the code's address ; with Shift or Ctrl, the memory's |
| Up, Down | The memory, a screenful back or on |
| F3 | Show a page of memory ; again, what the Z80 sees |
| F4, F6 | The page before, and after |
| Tab, held | The Aquarius+'s screen |
| F1 | Reset it |

## Controlling it from the PC

`source/scripts/control.py` controls the emulator from a PC while it runs : the board, over its USB-C cable, or with `-r` the PC version, if that was started with `-control`. In the Windows and Linux downloads it is beside the emulator, as `control.py`, and needs Python 3. It copies files, starts programs, presses keys, takes pictures, reads and changes memory, and measures the speed. [control.md](control.md) has all its commands, as `-h` does.

```
control.py put game.aqx /software/aquarius-plus/             copy a program to the SD card
control.py type 'RUN "/software/aquarius-plus/game.aqx"\n'   run it
control.py shot                                save the display, as shot.png
```

## The launcher

On a board with the launcher, which keeps several systems in its flash, **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift. The machine is stopped at once, as when the board is reset. Without the launcher it does nothing.
