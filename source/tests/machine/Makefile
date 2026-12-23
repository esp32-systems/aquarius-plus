include ../../environment/system.make
#
#       Tests the machine, on the PC (needs z80asm).
#
#       make            the machine's test program
#       make zex        ZEXDOC and ZEXALL, at once (ZEX is the directory with zexdoc.com and
#                       zexall.com, which aren't kept here)
#
EMULATOR = $(ROOTDIR)../build/aquarius
ZEX = $(CURDIR)/build

test: build/machine.bin
	$(EMULATOR) -headless -speed 0 -test build/machine.bin

build/%.bin: %.asm
	mkdir -p build
	z80asm -o $@ $<

build/%.test: build/zexshim.bin $(ZEX)/%.com
	cat $^ >$@

zex: build/zexdoc.test build/zexall.test
	$(EMULATOR) -headless -speed 0 -test build/zexdoc.test >build/zexdoc.log & \
	$(EMULATOR) -headless -speed 0 -test build/zexall.test >build/zexall.log ; wait
	cat build/zexdoc.log build/zexall.log

emulator compile:

clean:
	rm -rf build

.PHONY: test zex emulator compile clean
.PRECIOUS: build/%.bin build/%.test
