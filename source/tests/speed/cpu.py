#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      cpu.py
#       Purpose :   Measures the Z80 alone, at Turbo : what each kind of instruction runs at.
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       make -C source/tests/speed [ARGS="-r"]      (or cpu.py [-r] [seconds], once that has built it)
#
#       The loops are in cpu.asm. The last figure is what they would come to if each ran for as
#       many T-states as the others.
#
import os,sys,time
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0,os.path.join(here,"../../scripts"))
import control

LOOPS = ("arithmetic","16 bit","memory","block moves","calls","branches","index","bits","ports","samples")

args = [a for a in sys.argv[1:] if a != "-r"]
seconds = float(args[0]) if args else 1
code = open(os.path.join(here,"build/cpu.bin"),"rb").read()
link = control.Link(control.RUNTIME_PORT if "-r" in sys.argv else control.DEFAULT_PORT,False)
try:
    link.Command("RESET","1","1");link.Command("RESUME");control.WaitScreen(link,"Ok",15)
    link.Command("PAUSE");control.WriteMemory(link,None,0x4000,code)
    link.Command("SPEED","0","0")
    total = 0
    for n,name in enumerate(LOOPS):
        link.Command("PAUSE")
        link.Command("SETREG","PC","{0:X}".format(code[n * 2] | code[n * 2 + 1] << 8));link.Command("SETREG","SP","6800")
        link.Command("RESUME");time.sleep(0.2)
        a = control.Stats(link);time.sleep(seconds);b = control.Stats(link)
        speed = (b[1] - a[1]) / (b[0] - a[0])
        total += 1 / speed
        print("{0:<12} {1:7.2f}MHz".format(name,speed),flush = True)
    print("{0:<12} {1:7.2f}MHz".format("All",len(LOOPS) / total))
    link.Command("SPEED","1","0");link.Command("RESET","1","1");link.Command("RESUME")
finally:
    link.Close()
