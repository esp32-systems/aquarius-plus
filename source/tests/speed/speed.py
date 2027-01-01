#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      speed.py
#       Purpose :   Measures real programs on the board : games, demos and BASIC.
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       speed.py [-r] [-pictures directory] [-seconds n] [program ...]
#
#       Each is started, played for a moment, and measured at the normal speed, at 7.16MHz and at
#       Turbo. The programs are in PROGRAMS, below ; with none given, all of them, which takes a few
#       minutes. The storage needs the games and demos from the Aquarius+'s SD card in /software/aquarius-plus. -r is the PC's
#       emulator.
#
#       "frames" is how many the machine did in a second, "drawn" how many of those were shown :
#       both should be 59.9. "core 0" is what the machine takes of it, "core 1" what isn't idle, and
#       "a line" the average time to draw one, which has to be under 63.6us.
#
import os,sys,time
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../scripts"))
import control

link = None

def Joy(value,seconds):                                                         # The first hand controller
    link.Command("JOY","0","{0:X}".format(value))
    time.sleep(seconds)

def Fire(times):
    for i in range(times):
        Joy(0x5F,0.3);Joy(0xFF,0.8)

def Keys(*names):
    for name in names:
        control.PressKeys(link,name,0.15)
        time.sleep(0.6)

def PlayJetPac():
    time.sleep(5)
    Keys("1")
    Fire(2)
    Joy(0xE9,0)                                                                 # Flying, to the right

def PlayGauntlet():
    control.Type(link,"1\\n",5)
    for i in range(40):                                                         # (It loads a level)
        time.sleep(0.2);link.Command("STATUS")

LOOP = "10 FOR I=1 TO 100:A=SIN(I)*I/7:NEXT:PRINT A;:GOTO 10\\nRUN\\n"

#
#       Name : what to type, how long to wait, what to do then
#
PROGRAMS = {
    "basic"     : ("",0,None),
    "loop"      : (LOOP,1,None),
    "jetpac"    : ('CD "/software/aquarius-plus/JetPac"\\nRUN "Jetpac.baq"\\n',4,PlayJetPac),
    "aqcadia"   : ('CD "/software/aquarius-plus/AQcadia"\\nRUN "aqcadia.aqx"\\n',4,lambda: Keys("return","space","1")),
    "tetris"    : ('RUN "/software/aquarius-plus/Tetris/tetris.aqx"\\n',3,lambda: Keys("return","space")),
    "gauntlet"  : ('CD "/software/aquarius-plus/Gauntlet"\\nRUN "run-me.bas"\\n',4,PlayGauntlet),
    "rgb"       : ('CD "/software/aquarius-plus/RGB-Kingdom"\\nRUN "run-me.bas"\\n',4,lambda: Keys("space","space")),
    "bitmaps"   : ('CD "/software/aquarius-plus/Bitmaps2"\\nRUN "run-me.bas"\\n',4,lambda: Keys("space","space")),
    "sprites"   : ('RUN "/software/aquarius-plus/PlusBasic/sprites.bas"\\n',4,None),
    "mdraw"     : ('RUN "/software/aquarius-plus/PlusBasic/mdraw.bas"\\n',4,None)
}

SPEEDS = (("Normal",1,0),("7.16MHz",1,1),("Turbo",0,0))

def Measure(seconds):                                                           # Frames, drawn, MHz, core 0 %, core 1 %, us a line
    time.sleep(0.3)
    a = control.Stats(link);control.Tasks(link);link.Command("LINETIMES")
    time.sleep(seconds)
    b = control.Stats(link);tasks = control.Tasks(link)
    lines = [int(n,16) for n in link.Command("LINETIMES").split()]
    us,cycles,busy,frames,drawn = [b[i] - a[i] for i in range(5)]
    idle = tasks["IDLE1"][1] if "IDLE1" in tasks else us
    line = lines[0] / lines[1] / lines[3] if lines[1] and lines[3] else 0
    return frames * 1e6 / us,drawn * 1e6 / us,cycles / us,busy * 100 / us,100 - idle * 100 / us,line

def Main():
    global link
    args = sys.argv[1:]
    def Option(name,value):
        if name in args:
            i = args.index(name);value = args[i + 1];del args[i:i + 2]
        return value
    pictures = Option("-pictures",None);seconds = float(Option("-seconds",2))
    link = control.Link(control.RUNTIME_PORT if "-r" in args else control.DEFAULT_PORT,False)
    try:
        print("{0:<10}{1:<9}{2:>7}{3:>7}{4:>7}{5:>8}{6:>8}{7:>8}".format("","","frames","drawn","MHz","core 0","core 1","a line"))
        for name in [a for a in args if a != "-r"] or PROGRAMS:
            typing,wait,play = PROGRAMS[name]
            link.Command("SPEED","1","0");link.Command("RESET","1","1");link.Command("RESUME")
            control.WaitScreen(link,"Ok",15)
            if typing:
                control.Type(link,typing,15)
            end = time.time() + wait
            while time.time() < end:                                            # (The link mustn't go quiet)
                time.sleep(0.2);link.Command("STATUS")
            if play is not None:
                play()
            for speed,times,turbo in SPEEDS:
                link.Command("SPEED",times,turbo)
                print("{0:<10}{1:<9}{2:7.1f}{3:7.1f}{4:7.2f}{5:7.0f}%{6:7.0f}%{7:6.1f}us".format(name,speed,*Measure(seconds)),flush = True)
            link.Command("SPEED","1","0")
            if pictures is not None:
                control.SavePNG(os.path.join(pictures,name + ".png"),control.Picture(link))
            Joy(0xFF,0)
        link.Command("RESET","1","1")
    finally:
        link.Close()

if __name__ == "__main__":
    Main()
