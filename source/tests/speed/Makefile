include ../../environment/system.make
#
#       Measures the Z80 alone (needs z80asm). ARGS="-r" for the PC's emulator.
#
test: build/cpu.bin
	python3 cpu.py $(ARGS)

build/%.bin: %.asm
	mkdir -p build
	z80asm -o $@ $<

emulator compile:

clean:
	rm -rf build

.PHONY: test emulator compile clean
