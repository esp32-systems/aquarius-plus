; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      zexshim.asm
;       Purpose :   Runs a CP/M program (ZEXDOC, ZEXALL) with nothing but its printing.
;       Date :      23rd December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       The program follows this, at $0100. BDOS functions 2 (print E) and 9 (print the text at
;       DE, ended by $) are all it has. Going back to 0 ends it.
;
            org 0
            jr start
            ds 5 - $,0
            jp $F000                        ; BDOS, high up, as the program puts its stack
start:      ld a,(running)                  ; below it.
            or a
            jr z,first
            xor a                           ; Finished
            out ($D1),a
stop:       jr stop
first:      ld a,33                         ; RAM in all the banks. This is the boot ROM until
            out ($F1),a                     ; the last.
            inc a
            out ($F2),a
            inc a
            out ($F3),a
            ld a,$0C                        ; Flat out, as far as it can go
            out ($FB),a
            ld a,32
            out ($F0),a
            ld a,1
            ld (running),a
            ld hl,bdos
            ld de,$F000
            ld bc,bdosEnd - bdos
            ldir
            ld sp,$F000
            jp $0100

bdos:       ld a,c                          ; (This is moved, so it only has relative jumps.)
            cp 2
            jr nz,text
            ld a,e
            out ($D0),a
            ret
text:       ld a,(de)
            cp '$'
            ret z
            out ($D0),a
            inc de
            jr text
bdosEnd:
running:    db 0
            ds $100 - $,0
