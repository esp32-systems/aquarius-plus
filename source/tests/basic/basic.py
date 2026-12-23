#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      basic.py
#       Purpose :   Tests that plusBASIC starts, runs a program and uses files.
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       basic.py [-r] : -r is the PC's emulator, run with -control ; without it, the board. It
#       types, and looks at the screen. Its files are in AQPTEST, which it makes and deletes.
#
import os,sys
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../scripts"))
import control as c

l=c.Link(c.RUNTIME_PORT if "-r" in sys.argv else c.DEFAULT_PORT,False);st=c.Storage(l);ok=True
def ty(t): c.Type(l,t,20);c.WaitScreen(l,None,20)
def scr(): return "\n".join(c.ScreenText(l))
def ck(n,v):
    global ok
    ok&=bool(v);print(("ok   " if v else "FAIL ")+n)
    if not v: print(scr())
if any(n[0].upper()=="AQPTEST" for n in st.List("/")):
    sys.exit("AQPTEST is on the storage already")
l.Command("RESET","1");c.WaitScreen(l,"RETURN key",15);ty("\\n");c.WaitScreen(l,"Ok",10)
ck("plusBASIC starts","plusBASIC v" in scr())
ty("CLS\\nMKDIR \"AQPTEST\"\\nCD \"AQPTEST\"\\nCD\\n");ck("CD","/AQPTEST" in scr().upper().replace('CD "AQPTEST"',''))
ty("CLS\\nNEW\\n10 FOR I=1 TO 5\\n20 PRINT I*I;\\n30 NEXT\\nRUN\\n");ck("a typed program runs","1 4 9 16 25" in scr())
ty("CLS\\nSAVE \"sq.bas\"\\n");ck("SAVE",any(n[0].lower()=="sq.bas" for n in st.List("AQPTEST")))
ty("CLS\\nDIR\\n");ck("DIR","sq.bas" in scr().lower())
ty("CLS\\nNEW\\nLIST\\nLOAD \"sq.bas\"\\nLIST\\n");ck("LOAD","20 PRINT I*I;" in scr())
ty("CLS\\nRUN\\n");ck("and it runs","1 4 9 16 25" in scr())
ty("CLS\\nLOAD \"none.bas\"\\n");ck("LOAD, not there","not found" in scr().lower())
ty("CLS\\nCD \"..\"\\nCD\\n");ck("CD ..","AQPTEST" not in scr())
for f in ("AQPTEST/sq.bas","AQPTEST"): st.Delete(f)
l.Close();print("ALL OK" if ok else "FAILED");sys.exit(not ok)
