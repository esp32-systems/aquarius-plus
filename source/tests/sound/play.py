#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      basic.py
#       Purpose :   Tests what the board's codec, or the PC, is given to play.
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       play.py [-r] : with -r the PC's emulator is run, recording with -wav. Without it, the
#       board is used, and gives the last sound its codec was sent. It is mono : both sides
#       should be the average of the Aquarius+'s left and right.
#
import os,struct,subprocess,sys,tempfile,time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0,os.path.join(HERE,"../../scripts"))
import control as c

mono = "-r" not in sys.argv
passed = failed = 0

def Check(name,ok,got,wanted):
    global passed,failed
    passed,failed = passed + bool(ok),failed + (not ok)
    if not ok:
        print("FAIL {0} : {1} not {2}".format(name,got,wanted))

def Sides(data):
    both = struct.unpack("<{0}h".format(len(data) // 2),data)
    return both[0::2],both[1::2]

def Record(writes):                                                             # A program which does them, then loops
    with tempfile.TemporaryDirectory() as d:
        with open(d + "/program","wb") as f:
            f.write(b"".join(bytes((0x3E,value,0xD3,port)) for port,value in writes) + b"\x18\xFE")
        subprocess.run([HERE + "/../../../build/aquarius","-headless","-speed","0","-frames","60","-storage",d,
                        "-wav",d + "/wav","-test",d + "/program"],stdout = subprocess.DEVNULL,check = True)
        with open(d + "/wav","rb") as f:
            return Sides(f.read()[-4800 * 4:])

def Listen(writes):
    for port,value in writes:
        link.Command("OUT","{0:X}".format(port),"{0:X}".format(value))
    time.sleep(0.6)                                                             # (The average settles.)
    return Sides(bytes.fromhex(link.Command("SOUND")))

if mono:
    link = c.Link(c.DEFAULT_PORT,False)
    link.Command("PAUSE");link.Command("RESET","1")
    link.Command("OUT","FB","0");link.Command("OUT","F0","20")                  # The Z80 loops, out of the way : it must be
    c.WriteMemory(link,None,0x100,b"\xF3\x18\xFE")                              # running, as a pause is silent.
    link.Command("SETREG","PC","100");link.Command("RESUME")
for chip,(data,number) in enumerate(((0xF6,0xF7),(0xF8,0xF9))):
    for channel,(l,r) in enumerate(((2,1),(2,2),(1,2))):
        writes = []
        for reg,value in ((channel * 2,99),(channel * 2 + 1,0),(7,0x3F & ~(1 << channel)),(8,0),(9,0),(10,0),(8 + channel,15)):
            writes += [(number,reg),(data,value)]
        sides = Listen(writes) if mono else Record(writes)
        name = "AY{0} {1}".format(chip + 1,"ABC"[channel])
        for side,part in enumerate(((l + r) / 2,) * 2 if mono else (l,r)):
            got,wanted = max(sides[side]) - min(sides[side]),1023 * 2 * part
            Check("{0} {1}, size".format(name,("left","right")[side]),abs(got - wanted) < wanted * 0.03,got,wanted)
            middle = (max(sides[side]) + min(sides[side])) / 2
            rises = [i for i in range(1,len(sides[side])) if sides[side][i-1] < middle <= sides[side][i]]
            got = (len(rises) - 1) * 48000 / (rises[-1] - rises[0]) if len(rises) > 1 else 0
            Check("{0} {1}, frequency".format(name,("left","right")[side]),abs(got - 1118.6) < 8,got,1118.6)
        if mono:
            Listen([(number,8 + channel),(data,0)])
if mono:
    link.Command("RESET","1");link.Close()
print("Playing : {0} passed, {1} failed".format(passed,failed))
sys.exit(failed != 0)
