# ESP32

`source/components/esp32`

What the Aquarius+'s ESP32 does for the Z80, through ports `$F4` and `$F5` : files, directories, the time, the keyboard's mode, the mouse and gamepads. `documents/development/hardware.md` lists the messages.

## Usage

```c
ESPInitialise(roms);                                        // Its built in files (esp:sysrom.bin)
ESPWriteControl(0x80);                                      // $F4 : start a message
ESPWriteData(byte);                                         // $F5
byte = ESPReadData();
```

A message is done as soon as its last byte comes, and the reply waits to be read. Files are done at once : the machine waits for the card. Requests to the network aren't : the reply comes when it does, and until then `$F4` says that there is nothing, as on a real one.

`source/tests/esp32/esp32.py` tests every message, and every error.

## Files

| File | |
| --- | --- |
| `src/esp32.c` | The messages |
| `src/esp32_files.c` | Files, the built in ones, and passing addresses to the network |
| `src/esp32_directory.c` | Listing directories, with 8.3 names and wildcards |
