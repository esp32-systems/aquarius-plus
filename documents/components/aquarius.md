# Aquarius

`source/components/aquarius`

The Aquarius+ itself : its memory and ports, running it in real time, and what is around it. `documents/development/hardware.md` describes the hardware.

## Required Modules

common, z80, aqvideo, ay8910, esp32, network, keyboard, hid, sound, storage, display.

## Usage

```c
if (!AQInitialise(aquariusROMs)) return 1;                  // The ROMs, from the storage
SNDSetSource(AQSoundRender);
while (COMAppRunning()) {
    AQUpdate();                                             // Runs a frame, if it is time to
    COMUpdate();
}
```

`AQRunFrame(draw)` runs a frame whatever the time is.

## How it works

- **Memory** is four banks of 16K. What the Z80 sees is a table of 64 pointers, one for each 1K, for reading, and another for writing. They change only when a bank does.
- **A frame** is 263 lines. For each, the Z80 runs for the line's time, then the line is drawn. While samples are being played, a line is done in 8 parts, so that their timing is right.
- **Speed** : a frame that is late isn't drawn, but at least 10 a second are. In unlimited turbo the Z80 is given as many cycles as fit in a frame (`AQAdjustUnlimited()`).
- **The first screen** is skipped by changing one instruction of plusBASIC as it starts, and putting it back.
- **Sound** is made by core 1, from a queue of what was written to the ports, and when.
- **Typing** (`AQType()`) gives a program its next key when it has looked for one and found none.

## Files

| File | |
| --- | --- |
| `include/aquarius_module.h` | The interface |
| `src/aquarius_machine.c` | Memory, ports, resetting, and a frame |
| `src/aquarius_run.c` | Real time : speed, pausing, statistics |
| `src/aquarius_keyboard.c` | The key matrix, the keyboard buffer, and typing |
| `src/aquarius_sound.c` | The AYs, the DAC and the beeper |
| `src/aquarius_input.c` | Hand controllers, gamepads and the mouse |
| `src/aquarius_cartridge.c` | Cartridges, from files |
| `source/aquarius/menu.c`, `settings.c` | The menu, and `aquarius.cfg`. They are in the application, not here |
