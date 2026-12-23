include ../../environment/system.make
#
#       Tests the keyboard, mouse and pads.
#
#       make            Builds inputtest.aqx, the Aquarius+ program (needs z80asm)
#       make live       Runs it on the board, listing each thing that is seen to work
#
build/inputtest.aqx: inputtest.asm
	mkdir -p build
	z80asm -o $@ $<

live: build/inputtest.aqx
	python3 live.py

emulator compile:

clean:
	rm -rf build

.PHONY: live emulator compile clean
