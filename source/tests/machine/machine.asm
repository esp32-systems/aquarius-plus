; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      machine.asm
;       Purpose :   Tests the machine : memory, ports, speed, lines, interrupts and reset.
;       Date :      23rd December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       Run by "make" in this directory (aquarius -test). It is started as the boot ROM is, and
;       is in RAM from page 32. Port $D0 prints a character, $D1 ends with an exit code : the
;       number of checks that failed.
;
;       Each check is : the value in A, then "call check", the value it should be, and its name.
;

PRINT:      equ $D0
EXIT:       equ $D1

            org 0
start:      in a,($F0)                      ; Page 0, the boot ROM, is in every bank now.
            ld b,a                          ; There is nowhere to write, so keep them in
            in a,($F1)                      ; registers.
            ld c,a
            in a,($F2)
            ld d,a
            in a,($F3)
            ld e,a
            in a,($FB)
            ld h,a
            ld a,32                         ; Go to page 32, which has the same as this.
            out ($F0),a
            jp begin

            ds $38 - $,0
            push af                         ; IM 1 : count it, and clear it.
            push hl
            ld hl,(irqCount)
            inc hl
            ld (irqCount),hl
            in a,($EF)
            ld (irqStatus),a
            out ($EF),a
            in a,($EC)
            ld (irqLine),a
            pop hl
            pop af
            ei
            ret

            ds $100 - $,0
begin:      ld sp,$3000
            ld a,(warm)                     ; After the reset the test asks for ?
            or a
            jp nz,afterReset
            push hl                         ; (H is $FB)
            push de
            push bc

            ld hl,name1
            call section
            pop bc
            ld a,b
            call check
            db 0,"$F0 is 0 after reset",0
            ld a,c
            call check
            db 0,"$F1 is 0 after reset",0
            pop bc
            ld a,b
            call check
            db 0,"$F2 is 0 after reset",0
            ld a,c
            call check
            db 0,"$F3 is 0 after reset",0
            pop bc
            ld a,b
            call check
            db 0,"$FB is 0 after a cold reset",0

; *******************************************************************************************
;
;       Banks and pages. Bank 1 is what is tested, bank 2 shows the same page another way.
;
; *******************************************************************************************

            ld a,40                         ; RAM : what is written in one bank is in the other.
            out ($F1),a
            out ($F2),a
            ld a,$5A
            ld ($4123),a
            ld a,($8123)
            call check
            db $5A,"RAM page seen in two banks",0
            ld a,41
            out ($F1),a
            ld a,$A5
            ld ($4123),a
            ld a,($8123)
            call check
            db $5A,"Another page is other memory",0
            in a,($F1)
            call check
            db 41,"A bank register reads back",0
            ld a,63                         ; The last page
            out ($F1),a
            out ($F2),a
            ld a,$77
            ld ($7FFF),a
            ld a,($BFFF)
            call check
            db $77,"Page 63",0

            xor a                           ; The boot ROM : 256 bytes, again and again
            out ($F1),a
            ld a,($4000)
            ld hl,$7F00
            sub (hl)
            call check
            db 0,"The boot ROM repeats",0
            ld a,($4000)
            ld b,a
            cpl
            ld ($4000),a
            ld a,($4000)
            sub b
            call check
            db 0,"The boot ROM can't be written",0
            ld a,3
            out ($F1),a
            ld a,($4000)
            sub b
            call check
            db 0,"Page 3 is the boot ROM",0
            ld a,4
            out ($F1),a
            ld a,($4000)
            call check
            db $FF,"Page 4 is nothing",0
            ld a,19
            out ($F1),a
            ld a,($6000)
            call check
            db $FF,"Page 19 with no cartridge",0
            ld a,22
            out ($F1),a
            ld a,($4000)
            call check
            db $FF,"Page 22 is nothing",0

            ld a,20                         ; The video RAM, 16K
            out ($F1),a
            out ($F2),a
            ld a,$11
            ld ($4000),a
            ld a,$22
            ld ($7FFF),a
            ld a,($8000)
            call check
            db $11,"Video RAM, the start",0
            ld a,($BFFF)
            call check
            db $22,"Video RAM, the end",0
            ld a,21                         ; The character RAM, 2K, again and again
            out ($F1),a
            ld a,$33
            ld ($4005),a
            ld a,($4805)
            call check
            db $33,"Character RAM repeats after 2K",0
            ld a,($7805)
            call check
            db $33,"Character RAM repeats 8 times",0

; *******************************************************************************************
;
;       Overlay and read only
;
; *******************************************************************************************

            ld hl,name2
            call section
            ld a,40
            out ($F2),a
            ld a,40+$80                     ; Read only
            out ($F1),a
            ld a,$99
            ld ($8200),a
            ld a,$66
            ld ($4200),a
            ld a,($4200)
            call check
            db $99,"Read only RAM can't be written",0
            ld a,20+$80                     ; It doesn't protect the video RAM,
            out ($F1),a
            ld a,$66
            ld ($4200),a
            ld a,($4200)
            call check
            db $66,"Read only doesn't protect video RAM",0
            ld a,21+$80                     ; or the character RAM.
            out ($F1),a
            ld a,$67
            ld ($4200),a
            ld a,($4200)
            call check
            db $67,"Read only doesn't protect character RAM",0

            xor a
            out ($E0),a                     ; 40 columns, page 0
            ld a,40+$C0                     ; Overlay, and read only
            out ($F1),a
            ld a,$12                        ; $3000-$37FF is the text RAM, under it nothing changes.
            ld ($B000),a
            ld a,$34
            ld ($7000),a
            ld a,($7000)
            call check
            db $34,"Overlay : the text RAM",0
            ld a,($B000)
            call check
            db $12,"Overlay : the RAM under it is safe",0
            ld a,$56                        ; $3800-$3FFF can be written, though it is read only.
            ld ($7800),a
            ld a,($B800)
            call check
            db $56,"Overlay : $3800 can be written",0
            ld a,$57
            ld ($7FFF),a
            ld a,($BFFF)
            call check
            db $57,"Overlay : $3FFF can be written",0
            ld a,$98
            ld ($AFFF),a
            ld a,$58
            ld ($6FFF),a
            ld a,($6FFF)
            call check
            db $98,"Overlay : $2FFF is still read only",0
            ld a,41+$40                     ; The same text RAM in another bank
            out ($F2),a
            ld a,($B000)
            call check
            db $34,"The text RAM is the same in any bank",0
            ld a,4+$40                      ; Overlay on a page with nothing there
            out ($F1),a
            ld a,($7000)
            call check
            db $34,"Overlay on page 4 : the text RAM",0
            ld a,($7800)
            call check
            db $FF,"Overlay on page 4 : nothing at $3800",0
            ld a,20+$40                     ; Overlay on the video RAM : writes go to both.
            out ($F1),a
            ld a,$41
            ld ($7010),a
            ld a,($B010)
            call check
            db $41,"Overlay on page 20 : text RAM written",0
            ld a,20
            out ($F1),a
            ld a,($7010)
            call check
            db $41,"Overlay on page 20 : video RAM written",0

            ld a,40+$40                     ; The text RAM's two pages, in 40 columns
            out ($F1),a
            ld a,$01
            ld ($7000),a                    ; Page 0 : character 0,
            ld a,$02
            ld ($7400),a                    ; and its colours
            ld a,$80
            out ($E0),a
            ld a,$03
            ld ($7000),a                    ; Page 1
            ld a,$04
            ld ($7400),a
            xor a
            out ($E0),a
            ld a,($7000)
            call check
            db $01,"Text page 0 : character",0
            ld a,($7400)
            call check
            db $02,"Text page 0 : colours",0
            ld a,$80
            out ($E0),a
            ld a,($7000)
            call check
            db $03,"Text page 1 : character",0
            ld a,$40                        ; 80 columns : 2K of characters, page 0's then page 1's
            out ($E0),a
            ld a,($7000)
            call check
            db $01,"80 columns : character 0",0
            ld a,($7400)
            call check
            db $03,"80 columns : character 1024",0
            ld a,$C0                        ; or of colours
            out ($E0),a
            ld a,($7000)
            call check
            db $02,"80 columns : colour 0",0
            ld a,($7400)
            call check
            db $04,"80 columns : colour 1024",0
            xor a
            out ($E0),a

; *******************************************************************************************
;
;       Ports
;
; *******************************************************************************************

            ld hl,name3
            call section
            ld hl,portTable                 ; Port, what is written, what is read
portLoop:   ld a,(hl)
            or a
            jr z,portDone
            ld c,a
            inc hl
            ld a,(hl)
            out (c),a
            inc hl
            in a,(c)
            sub (hl)                        ; (0 if it is right)
            inc hl
            ld b,a
            ld a,c
            ld (portNumber),a
            ld a,b
            push hl
            call check
            db 0,"A port reads back what it should",0
            pop hl
            jr portLoop
portDone:   xor a
            out ($E0),a
            ld a,63                         ; Sprites are each different.
            out ($E4),a
            ld a,$12
            out ($E7),a
            ld a,62
            out ($E4),a
            ld a,$34
            out ($E7),a
            ld a,63
            out ($E4),a
            in a,($E7)
            call check
            db $12,"Sprites are separate",0
            ld a,2                          ; The palette's first colours
            out ($EA),a
            in a,($EB)
            call check
            db $11,"Palette 1 at power on : green and blue",0
            ld a,3
            out ($EA),a
            in a,($EB)
            call check
            db $0F,"Palette 1 at power on : red",0
            ld a,$1F
            out ($EB),a
            in a,($EB)
            call check
            db $0F,"Red is 4 bits",0
            in a,($D3)
            call check
            db $FF,"A port not there",0
            ld bc,$00FF
            in a,(c)
            call check
            db $FF,"No keys down",0
            in a,($FA)
            call check
            db 0,"No keys typed",0
            ld a,1                          ; SYSCTRL bit 0 hides $E0-$F5, $F8 and $F9.
            out ($FB),a
            in a,($E7)
            call check
            db $FF,"SYSCTRL bit 0 hides $E7",0
            in a,($F0)
            call check
            db $FF,"SYSCTRL bit 0 hides $F0",0
            ld a,55
            out ($F1),a                     ; (Not written)
            in a,($F4)
            call check
            db $FF,"SYSCTRL bit 0 hides $F4",0
            in a,($FA)
            call check
            db 0,"SYSCTRL bit 0 doesn't hide $FA",0
            in a,($FB)
            call check
            db 1,"SYSCTRL bit 0 doesn't hide $FB",0
            xor a
            out ($FB),a
            in a,($F1)
            sub 55
            jr z,hidden
            xor a
            inc a
hidden:     call check
            db 1,"SYSCTRL bit 0 stops writes too",0
            ld a,$0E
            out ($FB),a
            in a,($FB)
            call check
            db $0E,"SYSCTRL reads back",0
            xor a
            out ($FB),a

; *******************************************************************************************
;
;       Lines, and the Z80's speed. The loop is 33 T-states, and a frame 59718.75 : 1809 at
;       normal speed, 3619 in turbo, 14477 unlimited. It can be a line's worth out.
;
; *******************************************************************************************

            ld hl,name4
            call section
            xor a
            call countFrame                 ; HL is how many times round.
            ld de,1809
            call near
            call check
            db 0,"3.58MHz : loops in a frame",0
            ld a,$04
            call countFrame
            ld de,3619
            call near
            call check
            db 0,"7.16MHz : loops in a frame",0
            ld a,$08                        ; (Unlimited needs turbo too.)
            call countFrame
            ld de,1809
            call near
            call check
            db 0,"SYSCTRL bit 3 alone does nothing",0
            ld a,$0C
            call countFrame
            ld de,14477
            call near
            call check
            db 0,"28.6MHz : loops in a frame",0
            xor a
            out ($FB),a

            ld a,15                         ; $FD
            call waitLine
            in a,($FD)
            call check
            db 0,"$FD on line 15",0
            ld a,16
            call waitLine
            in a,($FD)
            call check
            db 1,"$FD on line 16",0
            ld a,215
            call waitLine
            in a,($FD)
            call check
            db 1,"$FD on line 215",0
            ld a,216
            call waitLine
            in a,($FD)
            call check
            db 0,"$FD on line 216",0

            ld a,100                        ; Count the lines until it is back to 100.
            call waitLine
            ld b,0
            ld c,100
            ld d,0                          ; D : the highest
lineLoop:   in a,($EC)
            cp c
            jr z,lineLoop
            inc b                           ; (B wraps : 256 different values)
            ld c,a
            cp d
            jr c,lineLower
            ld d,a
lineLower:  cp 100
            jr nz,lineLoop
            ld a,b
            call check
            db 0,"VLINE has 256 values",0
            ld a,d
            call check
            db 255,"VLINE goes to 255",0

; *******************************************************************************************
;
;       Interrupts
;
; *******************************************************************************************

            ld hl,name5
            call section
            im 1
            ld a,3
            out ($EF),a
            ld a,239                        ; The vertical blank bit is set on line 240,
            call waitLine
            in a,($EF)
            and 1
            call check
            db 0,"IRQSTAT bit 0 on line 239",0
            ld a,240
            call waitLine
            in a,($EF)
            and 1
            call check
            db 1,"IRQSTAT bit 0 on line 240",0
            ld a,2
            out ($EF),a
            in a,($EF)
            and 1
            call check
            db 1,"Writing 2 doesn't clear bit 0",0
            ld a,1
            out ($EF),a
            in a,($EF)
            and 1
            call check
            db 0,"Writing 1 clears bit 0",0
            ld a,50                         ; The line bit on VIRQLINE
            call waitLine
            ld a,123
            out ($ED),a
            ld a,2
            out ($EF),a
            ld a,122
            call waitLine
            in a,($EF)
            and 2
            call check
            db 0,"IRQSTAT bit 1 on the line before",0
            ld a,123
            call waitLine
            in a,($EF)
            and 2
            call check
            db 2,"IRQSTAT bit 1 on the line",0

            ld a,3                          ; Now with interrupts. None unless they are in the mask :
            out ($EF),a
            xor a
            out ($EE),a
            ld hl,0
            ld (irqCount),hl
            ei
            call frames10
            ld a,(irqCount)
            call check
            db 0,"No interrupts with the mask 0",0
            ld a,3
            out ($EF),a
            ld a,1                          ; the vertical blank,
            out ($EE),a
            call frames10
            ld a,(irqCount)
            call check
            db 10,"10 vertical blanks in 10 frames",0
            ld a,(irqLine)
            call check
            db 240,"The interrupt is on line 240",0
            ld hl,0
            ld (irqCount),hl
            ld a,2                          ; the line,
            out ($EF),a
            out ($EE),a
            call frames10
            ld a,(irqCount)
            call check
            db 10,"10 line interrupts in 10 frames",0
            ld a,(irqLine)
            call check
            db 123,"The interrupt is on line 123",0
            ld hl,0
            ld (irqCount),hl
            ld a,3                          ; and both.
            out ($EF),a
            out ($EE),a
            call frames10
            ld a,(irqCount)
            call check
            db 20,"Both : 20 in 10 frames",0
            ld hl,0                         ; A HALT waits for one.
            ld (irqCount),hl
            halt
            ld a,(irqCount)
            call check
            db 1,"HALT waits for an interrupt",0
            di
            ld a,240                        ; It is a level : one that came with interrupts off
            call waitLine                   ; is taken when they are on.
            ld hl,0
            ld (irqCount),hl
            ei
            nop
            nop
            di
            ld a,(irqCount)
            call check
            db 1,"An interrupt waits while they are off",0
            xor a
            out ($EE),a

; *******************************************************************************************
;
;       Reset. A reset from $FB is a warm one, and the memory is as it was.
;
; *******************************************************************************************

            ld hl,name6
            call section
            ld a,$C3
            ld ($3123),a
            ld a,42                         ; (Things a reset should change)
            out ($F1),a
            ld a,$2D
            out ($E0),a
            ld a,99
            out ($ED),a
            ld a,1
            ld (warm),a
            ld a,$84
            out ($FB),a
            ld a,1                          ; (It should never get here.)
            call check
            db 0,"$FB bit 7 resets",0

afterReset: xor a                           ; H is $FB, D and E $F2 and $F3, B and C $F0 and $F1
            ld (warm),a
            push hl
            ld a,b
            or c
            or d
            or e
            call check
            db 0,"The banks are 0 after a warm reset",0
            pop hl
            ld a,h
            call check
            db $80,"$FB is $80 after a warm reset",0
            in a,($E0)
            call check
            db 0,"VCTRL is 0 after a warm reset",0
            in a,($ED)
            call check
            db 0,"VIRQLINE is 0 after a warm reset",0
            ld a,($3123)
            call check
            db $C3,"RAM is kept by a warm reset",0
            ld a,63
            out ($E4),a
            in a,($E7)
            call check
            db $12,"Sprites are kept by a warm reset",0

            ld hl,nameEnd                   ; The end : how many failed.
            call printString
            ld a,(passed)
            call printByte
            ld hl,nameEnd2
            call printString
            ld a,(failed)
            call printByte
            ld a,10
            out (PRINT),a
            ld a,(failed)
            out (EXIT),a
stop:       jr stop

; *******************************************************************************************
;
;       Routines
;
; *******************************************************************************************

;
;       A should be the byte after the call ; its name follows that, ended by a 0. Only failures
;       are printed. All registers but AF are kept.
;
check:      ex (sp),hl
            push bc
            ld b,(hl)
            inc hl
            cp b
            jr nz,checkFail
            ld a,(passed)
            inc a
            ld (passed),a
checkSkip:  ld a,(hl)
            inc hl
            or a
            jr nz,checkSkip
            pop bc
            ex (sp),hl
            ret
checkFail:  ld c,a
            ld a,(failed)
            inc a
            ld (failed),a
            push hl
            ld hl,nameFail
            call printString
            pop hl
            push hl
            call printString
            ld a,':'
            out (PRINT),a
            ld a,c
            call printHex
            ld a,'/'
            out (PRINT),a
            ld a,b
            call printHex
            ld a,'('
            out (PRINT),a
            ld a,(portNumber)
            call printHex
            ld a,')'
            out (PRINT),a
            ld a,10
            out (PRINT),a
            pop hl
            jr checkSkip

section:    call printString
            ld a,10
            out (PRINT),a
            ret

printString:ld a,(hl)
            inc hl
            or a
            ret z
            out (PRINT),a
            jr printString

printHex:   push af
            rrca
            rrca
            rrca
            rrca
            call printDigit
            pop af
printDigit: and 15
            add a,$90
            daa
            adc a,$40
            daa
            out (PRINT),a
            ret

printByte:  ld b,100                        ; Decimal
            call printPart
            ld b,10
            call printPart
            add a,'0'
            out (PRINT),a
            ret
printPart:  ld c,'0'-1
printSub:   inc c
            sub b
            jr nc,printSub
            add a,b
            push af
            ld a,c
            out (PRINT),a
            pop af
            ret

;
;       Wait for the start of line A : until it is another, then until it is A.
;
waitLine:   push bc
            ld b,a
waitLine1:  in a,($EC)
            cp b
            jr z,waitLine1
waitLine2:  in a,($EC)
            cp b
            jr nz,waitLine2
            pop bc
            ret

;
;       Wait for 10 frames, from line 0 to line 0, counting interrupts from the first.
;
frames10:   ld c,10
            xor a
            call waitLine
            di
            ld hl,0
            ld (irqCount),hl
            ei
frames10a:  xor a
            call waitLine
            dec c
            jr nz,frames10a
            ret

;
;       Count how many times a 33 T-state loop runs in a frame, with $FB set to A.
;
countFrame: out ($FB),a
            ld a,1
            out ($EF),a
countWait:  in a,($EF)
            rrca
            jr nc,countWait
            ld a,1
            out ($EF),a
            ld hl,0
countLoop:  inc hl                          ; 6
            in a,($EF)                      ; 11
            rrca                            ; 4
            jr nc,countLoop                 ; 12
            ret

;
;       A is 0 if HL is within 8 lines' loops in 1000 or so of DE : 1 in 128.
;
near:       push de
            or a
            sbc hl,de
            jr nc,near1
            ex de,hl                        ; (Make it positive.)
            ld hl,0
            or a
            sbc hl,de
near1:      pop de
            srl d                           ; DE / 128
            rr e
            ld a,e
            ld e,d
            ld d,0
            rla                             ; (DE is DE / 256, and the bit below it)
            ex de,hl
            adc hl,hl
            or a
            sbc hl,de                       ; Allowed - difference
            ld a,0
            ret nc
            inc a
            ret

portTable:  db $E1,$A5,$A5, $E2,$FF,$01, $E3,$5A,$5A, $E4,$FF,$3F, $E5,$12,$12, $E6,$FF,$01
            db $E7,$34,$34, $E8,$56,$56, $E9,$78,$78, $EA,$FF,$7F, $ED,$9A,$9A, $EE,$FF,$03
            db $E0,$2D,$2D, $E0,$12,$12, $E1,$00,$00, $E2,$00,$00, $E3,$00,$00, $EE,$00,$00
            db $E9,$00,$00, $F2,$E9,$E9, $F3,$2A,$2A, 0

name1:      db "Banks and pages",0
name2:      db "Overlay and read only",0
name3:      db "Ports",0
name4:      db "Lines and speed",0
name5:      db "Interrupts",0
name6:      db "Reset",0
nameFail:   db "  FAILED : ",0
nameEnd:    db "Passed ",0
nameEnd2:   db ", failed ",0

passed:     db 0
failed:     db 0
warm:       db 0
portNumber: db 0
irqCount:   dw 0
irqStatus:  db 0
irqLine:    db 0
