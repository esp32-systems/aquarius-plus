#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      speed.py
#       Purpose :   Measures how long the board takes to draw the worst pictures.
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       speed.py [seconds] : how long to measure each for (default 4), at real speed.
#
#       A line is shown for 63.6us, and core 1 must draw it in that, on average. If it can't,
#       or the Z80 waits for it too often, frames are lost : "of them drawn" is below 60.
#
import random,sys
import video
from video import control,Out

#
#       The program : it writes the video RAM and scrolls, all the time. So each line has new
#       registers, and the Z80 always waits for the line before.
#
BUSY = bytes((0x21,0x00,0xE0,                                                   #       LD HL,$E000
              0x77,                                                             # loop: LD (HL),A
              0xD3,0xE1,0x3C,                                                   #       OUT ($E1),A : INC A
              0x2C,0x20,0xF9,                                                   #       INC L : JR NZ,loop
              0x3C,0x18,0xF6))                                                  #       INC A (so all change) : JR loop

def Scene(name,mode,sprites,busy,seconds,page = 0x14):
    m = video.RandomGraphics(mode)
    if sprites is not None:
        for i in range(64):                                                     # Each can be seen on every one of its lines.
            y = sprites if isinstance(sprites,int) else i * 184 // 63
            m.sprites[i] = (random.randrange(312),y,256 + random.randrange(256),0xF8)
    video.Send(m)
    Out(0xF3,page)
    video.control.WriteMemory(video.link,None,0x200,BUSY)
    video.link.Command("SETREG","PC","200" if busy else "100")
    print("\n" + name)
    control.Measure(video.link,seconds,1,False)
    Out(0xF3,0x3F)

random.seed(1)
video.link = control.Link(control.DEFAULT_PORT,False)
try:
    video.Start()
    seconds = float(sys.argv[1]) if len(sys.argv) > 1 else 4
    T = video.TEXT|video.TEXTFRONT
    Scene("Text, still",video.TEXT,None,False,seconds)
    Scene("Text, the characters being written",video.TEXT,None,True,seconds,0x15)
    Scene("Tiles, scrolling, sprites everywhere, text in front, the RAM being written",T|video.TILES|video.SPRITES,(),True,seconds)
    Scene("The same, with 64 sprites all on the same 16 lines",T|video.TILES|video.SPRITES,100,True,seconds)
    Scene("4 bit bitmap being written, sprites and 80 column text",T|video.COLUMNS80|video.BITMAP4|video.SPRITES,(),True,seconds)
    video.link.Command("RESET","1");video.link.Command("RESUME")
finally:
    video.link.Close()
