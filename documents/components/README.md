# The components

Each is a directory in `source/components`, with an `include` (its interface) and a `src`. They are the same code on the board and the PC ; what differs is inside `#ifdef RUNTIME`, or has a PC version in `source/shared/runtime/source`.

| Component | Does |
| --- | --- |
| [aquarius](aquarius.md) | The machine : memory, ports, running, the keyboard, sound, controllers, the menu and settings |
| [aqvideo](aqvideo.md) | The video |
| [ay8910](ay8910.md) | The AY-3-8910 sound chip |
| [control](control.md) | Control from the PC |
| [esp32](esp32.md) | The ESP32's messages : files, the time, the mouse and gamepads |
| [network](network.md) | The network |
| [z80](z80.md) | The Z80, and its debugger |

The rest are the hardware, and come from c65-emulator, by the same author : `common` (logging, time, starting), `display` (HDMI, or a window), `sound` (the codec, or SDL), `storage` (the SD card, a USB key, or a directory), `usb`, `keyboard` and `hid` (mice and gamepads).

## Which core does what, on the board

| Core | |
| --- | --- |
| 0 | The Z80 and the machine, `control.py`'s commands |
| 1 | Drawing the lines, sound, USB, the network |
