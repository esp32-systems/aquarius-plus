#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      esp32.py
#       Purpose :   Tests the ESP32's messages, on the PC or the board.
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       esp32.py [-r] [part ...]
#
#       Each message goes through the ports $F4 and $F5, as a program's does, by control.py's
#       link. -r is the PC's emulator, run with -control ; without it, the board. The parts are
#       below, in PARTS ; with none given, all of them. It ends with 0 if everything passed.
#
import os,re,sys,time
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../scripts"))
import control

NOTFOUND,TOOMANY,PARAMETER,EOF,EXISTS,OTHER,NODISK,NOTEMPTY,PROTECTED = [bytes([256 - n]) for n in range(1,10)]
OK = b"\0"

link = None
failed = passed = 0

def Send(*parts):                                                               # Numbers are bytes, text gets its 0.
    data = b"".join(bytes([p]) if isinstance(p,int) else p.encode() + b"\0" if isinstance(p,str) else p for p in parts)
    return bytes.fromhex(link.Command("ESP32",control.Hex(data)))

def Check(name,got,wanted):
    global failed,passed
    ok = wanted(got) if callable(wanted) else got == wanted
    if ok:
        passed += 1
    else:
        failed += 1
        print("FAIL {0} : {1}{2}".format(name,got," not {0}".format(wanted) if not callable(wanted) else ""))

def Messages():
    Check("version",Send(0x02),lambda r: len(r) > 1 and r[-1] == 0)
    Check("an unknown command",Send(0x7F),b"")
    Check("and one after it",Send(0x03,1),PARAMETER)
    link.Command("OUT","F4","80");link.Command("OUT","F5","3")                  # Half a message, then a new one.
    Check("a message started again",Send(0x03,1),PARAMETER)
    for port,value in (("F4",0x80),("F5",3),("F5",1)):                          # A byte at a time
        Check("nothing yet",bytes.fromhex(link.Command("PORTS"))[0x14] & 1,0)
        link.Command("OUT",port,"{0:X}".format(value))
    ports = bytes.fromhex(link.Command("PORTS"))
    Check("a reply is waiting",ports[0x14:0x16],b"\x01" + PARAMETER)
    Check("reset has no reply",Send(0x01),b"")

def System():
    Check("date and time",Send(0x03,0),lambda r: re.fullmatch(rb"\0\d{14}\0",r) is not None)
    if link.port_name.startswith("tcp"):                                        # (The board has no clock yet.)
        now = time.strftime("%Y%m%d%H%M").encode()
        Check("it is now",Send(0x03,0)[1:13],lambda r: abs(int(r) - int(now)) <= 1)
    Check("date and time, type 1",Send(0x03,1),PARAMETER)
    Check("version",Send(0x02),lambda r: re.fullmatch(rb"[ -~]+\0",r) is not None)
    Check("keyboard mode",Send(0x08,7),OK)
    Check("mouse",Send(0x0C),NOTFOUND)
    Check("controller",Send(0x0E,0),b"\0" * 9)                                     # (All 0 if there isn't one.)
    Check("MIDI",Send(0x0F,0,1),b"\0\0\0")
    Send(0x01)

RD,WR,RW,APPEND,CREATE,TRUNCATE,NEW = 0,1,2,4,8,16,32
FILE = "ESPTEST.TMP"                                                            # Only ever these on the card,
DIR = "ESPTEST.DIR"                                                             # and they are deleted.

def Word(n):
    return bytes([n & 255,(n >> 8) & 255])

def Long(n):
    return Word(n) + Word(n >> 16)

def Data(data):                                                                 # READ's reply
    return OK + Word(len(data)) + data

def Files():
    Send(0x01)
    if FILE.encode() in link.Command("DIR","2F").encode() or Send(0x10,RD,FILE) != NOTFOUND:
        raise control.ControlError(FILE + " is there already")
    big = bytes(i * 7 & 255 for i in range(3000))
    Check("open to read, not there",Send(0x10,RD,FILE),NOTFOUND)
    Check("open to write, not there",Send(0x10,WR,FILE),NOTFOUND)
    Check("open, bad mode",Send(0x10,3,FILE),PARAMETER)
    Check("create",Send(0x10,WR|CREATE,FILE),OK)
    Check("write",Send(0x13,0,Word(3000),big),OK + Word(3000))
    Check("write none",Send(0x13,0,Word(0)),OK + Word(0))
    Check("tell",Send(0x15,0),OK + Long(3000))
    Check("read, not open to",Send(0x12,0,Word(1)),OTHER)
    Check("close",Send(0x11,0),OK)
    for name,m in (("close",(0x11,0)),("read",(0x12,0,Word(1))),("write",(0x13,0,Word(1),b"x")),("seek",(0x14,0,Long(0))),
                   ("tell",(0x15,0)),("read line",(0x21,0,Word(9))),("lseek",(0x23,0,Long(0),0)),("close 255",(0x11,255))):
        Check(name + ", not open",Send(*m),PARAMETER)
    Check("it must be new",Send(0x10,WR|CREATE|NEW,FILE),EXISTS)
    Check("open to read",Send(0x10,RD,"/" + FILE.lower()),OK)
    Check("read all",Send(0x12,0,Word(4000)),Data(big))
    Check("read at the end",Send(0x12,0,Word(10)),Data(b""))
    Check("seek",Send(0x14,0,Long(258)),OK)
    Check("read there",Send(0x12,0,Word(4)),Data(big[258:262]))
    Check("tell there",Send(0x15,0),OK + Long(262))
    Check("lseek on",Send(0x23,0,Long(8),1),OK + Long(270))
    Check("lseek back",Send(0x23,0,Long(-10),1),OK + Long(260))
    Check("lseek from the end",Send(0x23,0,Long(-5),2),OK + Long(2995))
    Check("read to the end",Send(0x12,0,Word(10)),Data(big[2995:]))
    Check("lseek before the start",Send(0x23,0,Long(-5),0),OK + Long(0))
    Check("lseek, bad place",Send(0x23,0,Long(0),3),PARAMETER)
    Check("seek past the end",Send(0x14,0,Long(5000)),OK)
    Check("stops there",Send(0x15,0),OK + Long(3000))
    Check("write, not open to",Send(0x13,0,Word(1),b"x"),OTHER)
    Check("a second",Send(0x10,RD,FILE),b"\1")
    Check("close all",Send(0x1F),OK)
    Check("they are closed",Send(0x15,1),PARAMETER)
    Check("append",Send(0x10,RW|APPEND,FILE),OK)
    Check("starts at the end",Send(0x15,0),OK + Long(3000))
    Check("append's write",Send(0x13,0,Word(2),b"ab"),OK + Word(2))
    Check("back",Send(0x23,0,Long(-3),2),OK + Long(2999))
    Check("read after writing",Send(0x12,0,Word(9)),Data(big[2999:] + b"ab"))
    Send(0x11,0)
    Check("create empties it",Send(0x10,RW|CREATE,FILE),OK)
    Check("it is empty",Send(0x12,0,Word(9)),Data(b""))
    text = b"one\r\ntwo\n\nfour is long"
    Send(0x13,0,Word(len(text)),text);Send(0x14,0,Long(0))
    for wanted in (b"one",b"two",b""):
        Check("line {0}".format(wanted),Send(0x21,0,Word(100)),OK + wanted + b"\0")
    Check("part of a line",Send(0x21,0,Word(5)),OK + b"four\0")
    Check("the rest",Send(0x21,0,Word(100)),OK + b" is long\0")
    Check("no more lines",Send(0x21,0,Word(100)),EOF)
    Send(0x11,0)
    for i in range(10):
        Check("open {0}".format(i),Send(0x10,RD,FILE),bytes([i]))
    Check("an eleventh",Send(0x10,RD,FILE),TOOMANY)
    Send(0x01)
    Check("reset closes them",Send(0x10,RD,FILE),OK)
    Send(0x01)
    link.Command("DELETE",control.Name("/" + FILE))

def FATNow():                                                                   # The date, as FAT has it
    t = time.localtime()
    return Word(((t.tm_year - 1980) << 9) | (t.tm_mon << 5) | t.tm_mday)

def Whole():
    Send(0x01)
    if Send(0x1D,DIR) != NOTFOUND:
        raise control.ControlError(DIR + " is there already")
    onBoard = not link.port_name.startswith("tcp")
    Check("where it starts",Send(0x1E),OK + b"/\0")
    Check("make directory",Send(0x1B,DIR),OK)
    Check("again",Send(0x1B,DIR),EXISTS)
    Check("make in one that isn't",Send(0x1B,DIR + "/no/new"),NOTFOUND)
    Check("status of a directory",Send(0x1D,DIR),lambda r: r[0] == 0 and r[5] == 1 and r[6:] == Long(0))
    Check("status of the top",Send(0x1D,"/"),OK + bytes(4) + b"\1" + Long(0))
    Check("status, not there",Send(0x1D,"/" + DIR + "/x"),NOTFOUND)
    Check("change directory",Send(0x1C,DIR),OK)
    Check("where it is",Send(0x1E),OK + b"/" + DIR.encode() + b"\0")
    Check("make one in it",Send(0x1B,"in"),OK)
    Check("create in that",Send(0x10,WR|CREATE,"in\\a.txt"),OK)
    Send(0x13,0,Word(5),b"hello");Send(0x11,0)
    Check("status of a file",Send(0x1D,"./in/../in/A.TXT"),lambda r: r[0] == 0 and (onBoard or r[1:3] == FATNow()) and r[5:] == b"\0" + Long(5))
    Check("change to a file",Send(0x1C,"in/a.txt"),PARAMETER)
    Check("change to none",Send(0x1C,"no"),NOTFOUND)
    Check("it hasn't changed",Send(0x1E),OK + b"/" + DIR.encode() + b"\0")
    Check("delete one with files",Send(0x19,"in"),OTHER)
    Check("rename",Send(0x1A,"in/a.txt","b.txt"),OK)
    Check("it has moved",Send(0x1D,"/" + DIR + "/b.txt"),lambda r: r[0] == 0)
    Check("rename, not there",Send(0x1A,"in/a.txt","c.txt"),NOTFOUND)
    Check("rename to one there",Send(0x1A,"b.txt","in"),EXISTS)
    Check("rename to itself",Send(0x1A,"b.txt","b.txt"),OK)
    Check("up two",Send(0x1C,"in/../.."),OK)
    Check("at the top",Send(0x1E),OK + b"/\0")
    Check("up from the top",Send(0x1C,".."),OK)
    Check("delete the top",Send(0x19,"/"),NOTFOUND)
    for name in ("/b.txt","/in",""):
        Check("delete " + name,Send(0x19,DIR + name),OK)
    Check("delete, not there",Send(0x19,DIR),NOTFOUND)
    Check("load an FPGA core, not there",Send(0x40,DIR),NOTFOUND)
    Send(0x01)

def List(*message):                                                             # The names, a / after directories
    r = Send(*message)
    if len(r) != 1 or r[0] > 127:
        return r
    names = []
    while (e := Send(0x18,r[0]))[0] == 0:
        names.append(e[10:-1].decode("latin-1") + ("/" if e[5] else ""))
    Check("end of the directory",e,EOF)
    Check("close the directory",Send(0x17,r[0]),OK)
    return names

def Directories():
    Send(0x01)
    if Send(0x1D,DIR) != NOTFOUND:
        raise control.ControlError(DIR + " is there already")
    Send(0x1B,DIR);Send(0x1C,DIR)
    Check("empty",List(0x16,""),[])
    files = ["b.txt","A.TXT","A long name.text","a long number.text","foo",".hidden","archive.tar.gz"]
    for f in files:
        Send(0x10,WR|CREATE,f);Send(0x13,0,Word(len(f)),f.encode());Send(0x11,0)
    Send(0x1B,"zdir");Send(0x1B,"Cdir")
    dirs = ["Cdir/","zdir/"]
    shown = ["A long name.text","a long number.text","A.TXT","archive.tar.gz","b.txt","foo"]
    Check("all",List(0x16,"."),dirs + shown)
    Check("by its whole name",List(0x16,"/" + DIR.lower()),dirs + shown)
    Check("*.txt",List(0x16,"*.txt"),["A.TXT","b.txt"])
    Check("?.txt",List(0x16,"./?.TXT"),["A.TXT","b.txt"])
    Check("*o*",List(0x16,"*o*"),["A long name.text","a long number.text","foo"])
    Check("foo*",List(0x16,"foo*"),["foo"])
    Check("*.gz",List(0x16,"*.gz"),["archive.tar.gz"])
    Check("no match",List(0x16,"x*"),[])
    Check("always directories",List(0x22,1,Word(0),"*.txt"),dirs + ["A.TXT","b.txt"])
    Check("hidden ones",List(0x22,2,Word(0),""),dirs + [".hidden"] + shown)
    Check("the parent",List(0x22,4,Word(0),""),["../"] + dirs + shown)
    Check("skip",List(0x22,0,Word(3),""),(dirs + shown)[3:])
    Check("skip too many",List(0x22,0,Word(300),""),[])
    r = List(0x20,"")
    Check("8.3",[n.upper() for n in r],lambda r: sorted(r) == sorted(["CDIR/","ZDIR/","A.TXT","ALONGN~1.TEX","ALONGN~2.TEX","ARCHIV~1.GZ","B.TXT","FOO"]))
    Check("8.3 by OPENDIREXT",List(0x22,8,Word(0),""),r)
    Check("open one by it",Send(0x10,RD,"ARCHIV~1.GZ"),OK)
    Check("it is the right one",Send(0x12,0,Word(99)),Data(b"archive.tar.gz"))
    r = Send(0x16,"b.txt")
    Check("not a directory",r,NOTFOUND)
    Check("not there",Send(0x16,"none"),NOTFOUND)
    d = Send(0x16,"b*")
    e = Send(0x18,d[0])
    Check("entry",e,lambda e: e[0] == 0 and e[5:] == b"\0" + Long(5) + b"b.txt\0")
    Check("its date is STAT's",e[1:10],Send(0x1D,"b.txt")[1:])
    Check("read, not open",Send(0x18,5),PARAMETER)
    Check("close, not open",Send(0x17,200),PARAMETER)
    for i in range(1,10):
        Check("open {0}".format(i),Send(0x16,""),bytes([i]))
    Check("an eleventh",Send(0x16,""),TOOMANY)
    Send(0x1F)
    Check("close all closes them",Send(0x18,0),PARAMETER)
    for f in files + ["zdir","Cdir"]:
        Check("delete " + f,Send(0x19,f),OK)
    Send(0x01)
    Check("delete the directory",Send(0x19,DIR),OK)

def BuiltIn():
    Send(0x01)
    here = os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../../build/roms/aquarius-plus/")
    names = ["boot.bin","default.chr","latin1b.chr","ptplay.bin","sysrom.bin","sysrom_s2.bin"]
    Check("directory",List(0x16,"esp:"),names)
    Check("wildcard",List(0x16,"ESP:*.CHR"),["default.chr","latin1b.chr"])
    Check("8.3",Send(0x20,"esp:"),PARAMETER)
    for name in names:
        wanted,got = open(here + name,"rb").read(),b""
        Check("open " + name,Send(0x10,RD,"esp:" + name.upper()),OK)
        while len(r := Send(0x12,0,Word(4000))) > 3:
            got += r[3:]
        Check(name + " is right",got == wanted,True)
        Check("status of " + name,Send(0x1D,"esp:/" + name)[5:],b"\0" + Long(len(wanted)))
        Send(0x11,0)
    Check("its date",Send(0x1D,"esp:boot.bin")[1:5],Word(0x5D2C) + Word(0x79ED))
    Check("boot ROM isn't one",Send(0x10,RD,"esp:fpgarom.bin"),NOTFOUND)
    Check("change to it",Send(0x1C,"esp:"),OK)
    Check("where it is",Send(0x1E),OK + b"/esp:\0")
    Check("open there",Send(0x10,RD,"boot.bin"),OK)
    Check("seek from the end",Send(0x23,0,Long(-3),2),OK + Long(736))
    Check("read there",Send(0x12,0,Word(9)),Data(open(here + "boot.bin","rb").read()[-3:]))
    Check("write",Send(0x13,0,Word(1),b"x"),PROTECTED)
    Send(0x11,0)
    for name,m in (("delete",(0x19,"boot.bin")),("rename",(0x1A,"boot.bin","b")),("make directory",(0x1B,"x"))):
        Check(name,Send(*m),OTHER)
    Check("and back",Send(0x1C,"/"),OK)
    Send(0x01)

PARTS = { "builtin":BuiltIn, "directories":Directories, "whole":Whole, "files":Files, "messages":Messages,"system":System }

def Main():
    global link
    args = sys.argv[1:]
    runtime = "-r" in args
    port = control.RUNTIME_PORT if runtime else control.DEFAULT_PORT
    link = control.Link(port,False)
    link.port_name = port
    try:
        link.Command("PAUSE")
        for part in [a for a in args if a != "-r"] or PARTS:
            PARTS[part]()
        link.Command("RESUME")
    finally:
        link.Close()
    print("ESP32 : {0} passed, {1} failed".format(passed,failed))
    return 1 if failed or not passed else 0

if __name__ == "__main__":
    sys.exit(Main())
