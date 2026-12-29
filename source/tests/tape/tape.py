#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      tape.py
#       Purpose :   Tests the cassette : CSAVE, then CLOAD, with the PC's emulator.
#       Date :      26th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       tape.py <directory with the ROMs>
#
#       Each is run by itself, all at once. A program that was loaded is saved to a file by plusBASIC, and has to be
#       the same as the one that was typed.
#
import concurrent.futures,os,subprocess,sys,tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
PROGRAM = os.path.join(HERE,"../../../build/aquarius")
ENV = dict(os.environ,SDL_VIDEODRIVER = "dummy",SDL_AUDIODRIVER = "dummy")
ONE = '10 PRINT "HELLO TAPE"\\n20 FOR I=1 TO 3:PRINT I:NEXT\\n'
TWO = '10 REM ANOTHER\\n'

def Run(tape,typing,frames,*options):                                           # The storage, afterwards
    d = tempfile.mkdtemp()
    os.mkdir(os.path.join(d,"aquarius-plus"));os.symlink(os.path.abspath(sys.argv[1]),os.path.join(d,"systems/roms/aquarius-plus"))
    if tape is not None: open(os.path.join(d,"in.caq"),"wb").write(tape)
    subprocess.run([PROGRAM,"-headless","-storage",d,"-speed","0","-frames",str(frames),"-type",typing] + list(options) +
                   (["-tape","/in.caq"] if tape is not None else []),env = ENV,capture_output = True,timeout = 60)
    return {n : open(os.path.join(d,n),"rb").read() for n in os.listdir(d) if n != "aquarius-plus"}

one = Run(None,ONE + 'CSAVE "ABC"\\n\\n',3500).get("ABC.caq",b"")
two = Run(one,TWO + 'CSAVE "DEF"\\n\\n',2600).get("in.caq",b"")
check = b"\xFF" * 12 + b"\0ABC\0\0\0" + b"\xFF" * 12 + b"\0"
results = [("CSAVE makes a file",one.startswith(check) and one.endswith(bytes(15))),
           ("a second is added to the tape",two.startswith(one) and b"\0DEF\0\0\0" in two[len(one):])]
TESTS = {
    "CLOAD"             : (one,'CLOAD\\n\\n',"ABC"),
    "CLOAD at 7.16MHz"  : (one,'SET FAST ON\\nCLOAD\\n\\n',"ABC"),
    "CLOAD the second"  : (two,'CLOAD "DEF"\\n\\n\\n',"DEF"),
    "CLOAD, twice"      : (one,'CLOAD\\n\\nNEW\\nCLOAD\\n\\n',"ABC"),
}

def Try(name):                                                                  # Load it, and save it as another
    tape,typing,wanted = TESTS[name]
    out = Run(tape,typing + 'CSAVE "OUT"\\n\\n',6500).get("in.caq",b"")
    program = lambda t,n: t[t.index(n) + 7 + 12:].split(bytes(10))[0].rstrip(b"\0") if n in t else None
    a = program(two,b"\0" + wanted.encode() + b"\0\0\0");b = program(out,b"\0OUT\0\0\0")
    return name,a is not None and a == b

with concurrent.futures.ThreadPoolExecutor(4) as pool: results += list(pool.map(Try,TESTS))
for name,good in results: print("{0:<32}{1}".format(name,"right" if good else "WRONG"))
sys.exit(not all(good for name,good in results))
