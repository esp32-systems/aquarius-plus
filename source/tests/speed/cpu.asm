; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      cpu.asm
;       Purpose :   Loops that measure the Z80 alone, run by cpu.py.
;       Date :      23rd December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       It is put at $4000, and starts with the address of each loop, in the order that cpu.py has
;       them. They never end, nothing is drawn differently, and interrupts are off.
;
            org $4000
            dw arithmetic,sixteen,memory,block,calls,branches,index,bits,ports,samples

buffer:     equ $5000                       ; 4K, for reading and writing

arithmetic: ld b,0                          ; 8 bit arithmetic, in registers
arith1:     add a,b
            xor c
            sub d
            and e
            inc a
            adc a,h
            or l
            cp b
            dec c
            sbc a,d
            inc e
            ld h,a
            ld l,c
            djnz arith1
            jr arithmetic

sixteen:    ld bc,$1234                     ; 16 bit loads and arithmetic
            ld de,(buffer)
            add hl,bc
            inc de
            add hl,de
            ex de,hl
            ld (buffer),hl
            dec bc
            or a
            sbc hl,bc
            jr sixteen

memory:     ld hl,buffer                    ; Copying and changing bytes
            ld de,buffer + $400
            ld b,0
mem1:       ld a,(hl)
            inc hl
            add a,3
            ld (de),a
            inc de
            ld a,(hl)
            xor c
            ld (hl),a
            inc hl
            djnz mem1
            jr memory

block:      ld hl,buffer                    ; Block moves
            ld de,buffer + $800
            ld bc,$800
            ldir
            jr block

calls:      ld bc,1                         ; Subroutines and the stack
call1:      call subroutine
            push bc
            pop de
            call subroutine
            jr call1
subroutine: push hl
            push af
            inc bc
            pop af
            pop hl
            ret

branches:   ld c,0                          ; Tests and jumps
branch1:    ld a,c
            and 3
            jr z,branch2
            cp 2
            jp nc,branch3
branch2:    inc c
            jr nz,branch1
            jr branches
branch3:    inc c
            jp branch1

index:      ld ix,buffer                    ; IX and IY
            ld iy,buffer + 16
index1:     ld a,(ix+1)
            add a,(iy+2)
            ld (ix+3),a
            inc (iy+4)
            ld b,(ix+5)
            bit 2,(iy+6)
            jr index1

bits:       ld b,8                          ; Multiplying : shifts and rotates
            ld hl,0
            ld de,$0123
bits1:      add hl,hl
            rl c
            jr nc,bits2
            add hl,de
bits2:      srl d
            rr e
            bit 0,e
            set 7,d
            djnz bits1
            jr bits

ports:      ld bc,$00FF                     ; The keyboard, and the AY
port1:      in a,(c)
            in a,($FF)
            ld a,7
            out ($F7),a
            jr port1

samples:    ld hl,buffer                    ; Playing a sample, a byte every 256 or so T-states
sample1:    ld a,(hl)
            out ($EC),a
            inc l
            ld b,18
sample2:    djnz sample2
            jr sample1
