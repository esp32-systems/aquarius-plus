#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      live.py    
#       Purpose :   Runs inputtest.aqx, to try a real keyboard, mouse and pads.        
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       live.py [-r] [-check] [seconds]
#
#       It builds the program, puts it on the storage, runs it, and lists each thing as it is
#       seen to work, for 300 seconds or as long as is asked. Then it lists what wasn't.
#       -r is the PC's emulator, run with -control ; without it, the board.
#       -check tries the program itself : it pretends to press and move everything.
#
import os,re,sys,time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0,os.path.join(HERE,"../../scripts"))
sys.path.insert(0,HERE)
import control,input as pretend

FILE = "/inputtest.aqx"
STATE = 0x3913

def Names():                                                                    # From the program, with what each is part of
    names = []
    text = open(os.path.join(HERE,"inputtest.asm")).read().split("\nitems:\n")[1]
    for line in text.split("\nnow:")[0].splitlines():
        m = re.match(r'\s+defb (?:HIDDEN|\d+,\d+,"(.+?)",0)\s*(?:;.*)?$',line)
        if m:
            names.append(m.group(1))
    for i,name in enumerate(names):
        group = "key" if i < 80 else "mouse" if i < 88 else "pad {0}".format(1 + (i - 88) // 32)
        if i >= 88 and 16 <= (i - 88) % 32 < 26:
            group = "hand controller {0}".format(1 + (i - 88) // 32)
        elif i >= 88 and (i - 88) % 32 in (26,27):
            group += " stick"
        names[i] = name and "{0} {1}".format(group,name)
    return names

def State(link,names):
    data = bytes.fromhex(link.Command("PEEK","{0:X}".format(STATE),"{0:X}".format(len(names))))
    return [n for n,d in zip(names,data) if n and d & 1]

def Start(link):
    program = open(os.path.join(HERE,"build/inputtest.aqx"),"rb").read()
    control.Storage(link).WriteAll(FILE,program)
    link.Command("RESET","1");link.Command("RESUME")
    control.WaitScreen(link,"RETURN key",20)
    control.Type(link,'\\nRUN "{0}"\\n'.format(FILE),20)
    control.WaitScreen(link,"STILL GREY",20)

def Pretend(link):                                                              # Everything once
    pretend.link = link
    keys = [k for k in control.KEYS if k not in ("enter","scroll","print","caps","esc","[","]","\\","`")]
    for k in keys:
        link.Command("KEYS","0",control.Hex(bytes([control.KEYS[k]])))
        time.sleep(0.06)
        link.Command("KEYS","0")
        time.sleep(0.02)
    for m in (1,2,4,8):
        link.Command("KEYS",str(m));time.sleep(0.06)
    link.Command("KEYS","0")
    link.Command("KEYS","0","65");time.sleep(0.06);link.Command("KEYS","0")      # (The menu key)
    for buttons in (0,1,2,4,0):
        pretend.Report("M",0,[20,0,8,0,1,0] + [buttons >> i & 1 for i in range(3)])
        time.sleep(0.06)
    name = 0x12345678                                                           # One pad : two would be the same device.
    pretend.Report("D",name,pretend.Pads([0x30,0x31,0x32,0x35]))
    for i in range(16):
        pretend.Send(name,1 << i,8,[128] * 4);time.sleep(0.06)
    for hat in range(8):
        pretend.Send(name,0,hat,[128] * 4);time.sleep(0.06)
    pretend.Send(name,0,8,[250,128,5,128]);time.sleep(0.06)
    pretend.Report("U",name)

def Main():
    args = sys.argv[1:]
    check = "-check" in args
    seconds = ([int(a) for a in args if a.isdigit()] or [300])[0]
    names = Names()
    link = control.Link(control.RUNTIME_PORT if "-r" in args else control.DEFAULT_PORT,False)
    try:
        Start(link)
        if not check:
            print("Press and move everything. Each is listed when it works.",flush = True)
        if check:
            Pretend(link)
            seconds = 0
        end,seen = time.time() + seconds,[]
        while True:
            now = State(link,names)
            for n in now:
                if n not in seen:
                    seen.append(n)
                    if not check:
                        print(n,flush = True)
            if time.time() >= end or len(seen) == len([n for n in names if n]):
                break
            time.sleep(0.2)
    finally:
        link.Close()
    missing = [n for n in names if n and n not in seen]
    print("{0} seen. Not seen : {1}".format(len(seen),", ".join(missing) or "none"))
    return 0

if __name__ == "__main__":
    sys.exit(Main())
