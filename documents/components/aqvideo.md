# Video

`source/components/aqvideo`

The Aquarius+'s video : text in 40 or 80 columns, tiles, two bitmaps, 64 sprites, four palettes, and interrupts.

## Usage

```c
AQVInitialise();
for (int line = 0;line < AQV_LINES;line++) {
    AQVStartLine(line);                                     // The registers and the interrupts for it
    ...                                                     // The Z80 runs : AQVReadPort(), AQVWritePort()
    AQVDrawLine();
}
```

Before writing to the video, character or text memory, call `AQVWaitForLines()`.

## How it works

`AQVRenderLine()` makes a line of colour numbers, 320 wide, or 640 if there is 80 column text. If the line isn't what is on the display already (a hash of each is kept), it is scaled to the display's 1280 x 720 and copied there.

On the board core 1 does that, while the Z80 carries on. Each line queued has a copy of the registers, so a change to them in the middle of the picture is exact. The memory isn't copied : a write to it waits for the lines before it. That is why a program that writes there all the time is the slowest to draw.

`source/tests/video/video.py` compares the picture with a separate model written in Python, pixel by pixel.

## Files

| File | |
| --- | --- |
| `include/aqvideo_module.h` | The interface |
| `src/aqvideo.c` | Registers, memory, lines and interrupts |
| `src/aqvideo_render.c` | What is on a line |
| `src/aqvideo_output.c` | The line to the display, and core 1's task |
