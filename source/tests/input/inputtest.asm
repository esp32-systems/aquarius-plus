; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      inputtest.asm
;       Purpose :   Shows the keyboard, mouse, gamepads and hand controllers, to try them all.
;       Date :      23rd December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       An Aquarius+ program : RUN "inputtest.aqx". Everything there is to press or move is on
;       the screen. It is grey until it has been seen, yellow while it is down, and then green.
;       The bottom line is how many are still grey. CTRL-ESC (reset) ends it.
;
;       It reads what programs do : the key matrix and buffer, the ESP32's GETMOUSE and
;       GETGAMECTRL, and the first AY's ports. live.py puts it on the board and runs it, and reads
;       "state", which is kept at $3913 for it.
;

ITEMS:      equ 152
HIDDEN:     equ 255
TEXT:       equ $3000                       ; The screen, 40 x 25, and its colours $400 after
GREY:       equ $80                         ; Not seen yet (light grey on black)
GREEN:      equ $20                         ; Seen
YELLOW:     equ $03                         ; Down now (black on yellow)

            org $38E1                       ; The file's header, then BASIC's 10 X=USR...
            defb $FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,0,"AQPLUS"
            defb $FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,0
            defw $390E,10                   ; Line 10 : CALL 14608 (this is at $3901)
            defb $DA,"14608:",$80,0
            defw 0

            jp start                        ; $3910
state:      ds ITEMS,0                      ; $3913 : bit 0 seen, bit 1 down now
shown:      ds ITEMS,0                      ; The state each is drawn in, HIDDEN for none

start:      di
            ld a,$09                        ; 40 columns of text, and sprites over it
            out ($E0),a
            in a,($FB)                      ; 7.16MHz
            and $7F
            or 4
            out ($FB),a
            ld hl,TEXT                      ; Clear the screen.
            ld de,TEXT + 1
            ld bc,1023
            ld (hl)," "
            ldir
            ld hl,TEXT + $400
            ld de,TEXT + $401
            ld bc,1023
            ld (hl),$70
            ldir
            ld b,63                         ; No sprites yet
spriteLoop: ld a,b
            out ($E4),a
            xor a
            out ($E9),a
            djnz spriteLoop
            out ($E4),a                     ; Sprite 0 is the pointer, pattern 0.
            out ($E9),a
            out ($E8),a
            in a,($F2)                      ; The video RAM is page 20. (The stack is in this
            ex af,af'                       ; bank, so it can't be used.)
            ld a,20
            out ($F2),a
            ld hl,arrow
            ld de,$8000
            ld bc,32
            ldir
            ex af,af'
            out ($F2),a
            ld hl,titles                    ; What doesn't change
titleLoop:  ld a,(hl)
            cp HIDDEN
            jr z,forget
            call position
titleCopy:  ld a,(hl)
            inc hl
            or a
            jr z,titleLoop
            ld (de),a
            inc de
            jr titleCopy
forget:     ld hl,shown                     ; Nothing is drawn yet.
            ld de,shown + 1
            ld bc,ITEMS - 1
            ld (hl),HIDDEN
            ldir

; *******************************************************************************************
;
;                                          The main loop
;
; *******************************************************************************************

main:       call keyboard
            call mouse
            ld b,0
            ld ix,pads
            call pad
            ld b,1
            ld ix,pads + 4
            call pad
            call update
            call numbers
waitIn:     in a,($FD)                      ; Wait for the end of the picture, so that
            rra                             ; nothing changes while it is shown.
            jr nc,waitIn
waitOut:    in a,($FD)
            rra
            jr c,waitOut
            call pointer
            call draw
            jr main

;
;       The matrix, a bit for each key down, and the function keys from the buffer.
;
keyboard:   ld hl,now
            ld bc,$FEFF
matrixLoop: in a,(c)
            cpl
            ld (hl),a
            inc hl
            rlc b
            jr c,matrixLoop                 ; (The 0 has gone all the way round.)
            ld de,0
keyLoop:    in a,($FA)
            or a
            jr z,keysDone
            ld (lastKey),a
            ld c,a
            and $E8                         ; $80-$87 F1 to F8, $90-$93 F9 to F12
            cp $80
            jr nz,keyLoop
            ld a,c
            and 7
            ld b,a
            inc b
            xor a
            scf
keyBit:     rla
            djnz keyBit
            bit 4,c
            jr nz,keyHigh
            or e
            ld e,a
            jr keyLoop
keyHigh:    and $0F
            or d
            ld d,a
            jr keyLoop
keysDone:   ld (now + 8),de
            ret

;
;       The mouse : its buttons, and whether it or the wheel has moved.
;
mouse:      ld a,$0C                        ; GETMOUSE
            call espStart
            call espRead
            or a
            ld c,0
            jr nz,mouseDone                 ; There isn't one.
            call espRead
            ld l,a
            call espRead
            ld h,a
            call espRead
            ld e,a
            call espRead
            and 7
            ld c,a
            call espRead
            or a
            jr z,mouseMoved
            set 4,c
            ld b,a
            ld a,(wheel)
            add a,b
            ld (wheel),a
mouseMoved: ld a,(mouseY)
            cp e
            ld a,e
            ld (mouseY),a
            ld de,(mouseX)
            ld (mouseX),hl
            jr nz,mouseYes
            or a
            sbc hl,de
            jr z,mouseHere
mouseYes:   ld a,(hadMouse)                 ; (Not the first time : that is only where it is.)
            or a
            jr z,mouseHere
            set 3,c
mouseHere:  ld a,1
            ld (hadMouse),a
mouseDone:  ld a,c
            ld (now + 10),a
            ret

;
;       Pad B (0 or 1), and that hand controller. IX is where its 4 bytes go.
;
pad:        push bc
            ld a,$0E                        ; GETGAMECTRL
            call espStart
            ld a,b
            out ($F5),a
            ld a,b                          ; Its sticks and triggers are kept to print.
            add a,a
            ld c,a
            add a,a
            add a,c
            ld e,a
            ld d,0
            ld hl,sticks
            add hl,de
            push hl
            call espRead                    ; (0)
            ld b,6
padLoop:    call espRead
            ld (hl),a
            inc hl
            djnz padLoop
            call espRead
            ld (ix+0),a
            call espRead
            ld (ix+1),a
            pop hl
            ld c,0                          ; Is either stick, or a trigger, more than half way ?
            call far
            call far
            jr nc,padRight
            set 2,c
padRight:   or a
            call far
            call far
            jr nc,padTrigger
            set 3,c
padTrigger: ld a,(hl)
            inc hl
            or (hl)
            rla
            jr nc,padHand
            set 4,c
padHand:    pop af                          ; Hand controller 1 is on port A, register 14.
            push af
            add a,14
            out ($F7),a
            in a,($F6)
            cpl
            ld e,a                          ; What is pressed. With bit 7 it is K2, 3, 5 or 6,
            ld d,0                          ; and what else is down is part of that.
            bit 7,e
            jr nz,handHigh
            bit 1,e                         ; The disc : the list has right, down, left, up.
            jr z,handDown
            set 0,d
handDown:   bit 0,e
            jr z,handLeft
            set 1,d
handLeft:   bit 3,e
            jr z,handUp
            set 2,d
handUp:     bit 2,e
            jr z,handK4
            set 3,d
handK4:     bit 5,e
            jr z,handK1
            set 7,d
            jr handK1
handHigh:   bit 5,e
            jr z,handK2
            set 6,d
handK2:     bit 2,e
            jr z,handK5
            set 5,d
handK5:     bit 1,e
            jr z,handK6
            set 0,c
handK6:     bit 0,e
            jr z,handK1
            set 1,c
handK1:     bit 6,e
            jr z,handDone
            set 4,d
handDone:   ld (ix+2),d
            ld (ix+3),c
            pop bc
            ret

;
;       Carry if (HL), a signed number, is far from 0, or carry was set. HL is moved on.
;
far:        push af
            ld a,(hl)
            inc hl
            add a,64                        ; -64 to 63 is 0 to 127
            rla
            jr c,farYes
            pop af
            ret
farYes:     pop af
            scf
            ret

;
;       The ESP32 : start a message, A, and read a byte of the reply (0 if there isn't one).
;
espStart:   push af
            ld a,$80
            out ($F4),a
            pop af
            out ($F5),a
            or a                            ; (Carry clear, for "far")
            ret

espRead:    push bc
            ld b,0
espWait:    in a,($F4)
            rra
            jr c,espReady
            djnz espWait
            pop bc
            xor a
            ret
espReady:   pop bc
            in a,($F5)
            or a
            ret

;
;       Each item's state, from the bits of what is down now.
;
update:     ld hl,state
            ld de,now
            ld b,ITEMS / 8
updateByte: ld a,(de)
            inc de
            ld c,a
            push bc
            ld b,8
updateBit:  ld a,(hl)
            and 1
            rrc c
            jr nc,updateNext
            ld a,3
updateNext: ld (hl),a
            inc hl
            djnz updateBit
            pop bc
            djnz updateByte
            ret

; *******************************************************************************************
;
;                                             Drawing
;
; *******************************************************************************************

;
;       Draw the items that have changed.
;
draw:       ld hl,items
            ld ix,state
            ld iy,shown
            ld b,ITEMS
drawLoop:   ld a,(hl)
            cp HIDDEN
            jr nz,drawItem
            inc hl
            jr drawNext
drawItem:   ld a,(ix+0)
            cp (iy+0)
            jr z,drawSkip
            ld (iy+0),a
            ld c,YELLOW
            bit 1,a
            jr nz,drawColour
            ld c,GREEN
            or a
            jr nz,drawColour
            ld c,GREY
drawColour: call position
drawCopy:   ld a,(hl)
            inc hl
            or a
            jr z,drawNext
            ld (de),a
            set 2,d                         ; Its colour
            ld a,c
            ld (de),a
            res 2,d
            inc de
            jr drawCopy
drawSkip:   inc hl
            inc hl
drawEnd:    ld a,(hl)
            inc hl
            or a
            jr nz,drawEnd
drawNext:   inc ix
            inc iy
            djnz drawLoop
            ret

;
;       DE is where (HL) row, (HL+1) column is on the screen. HL is moved past them.
;
position:   push bc
            ld b,(hl)
            inc hl
            ld c,(hl)
            inc hl
            push hl
            ld h,b
            ld l,c
            call address
            pop hl
            pop bc
            ret

address:    ld a,l                          ; The same for row H, column L. Changes A, BC, HL.
            ld l,h
            ld h,0
            add hl,hl
            add hl,hl
            add hl,hl
            ld b,h
            ld c,l
            add hl,hl
            add hl,hl
            add hl,bc                       ; Row x 40
            ld c,a
            ld b,TEXT / 256
            add hl,bc
            ex de,hl
            ret

;
;       The pointer, a sprite, goes where the mouse is.
;
pointer:    ld a,(hadMouse)
            or a
            ret z
            xor a
            out ($E4),a
            ld hl,(mouseX)
            ld a,l
            out ($E5),a
            ld a,h
            out ($E6),a
            ld a,(mouseY)
            out ($E7),a
            ld a,$80                        ; On, with the text's palette
            out ($E9),a
            ret

arrow:      defb $FF,$00,$00,$00            ; White, with a dark grey edge
            defb $F7,$F0,$00,$00
            defb $F7,$7F,$00,$00
            defb $F7,$77,$F0,$00
            defb $F7,$77,$7F,$00
            defb $F7,$77,$FF,$00
            defb $FF,$F7,$F0,$00
            defb $00,$0F,$F0,$00

;
;       The numbers : the last key, the mouse, sticks and triggers, and how many are left.
;
numbers:    ld a,(lastKey)
            ld de,TEXT + 9 * 40 + 29
            call hex
            ld a,(lastKey)
            cp 32
            jr c,noKey
            cp 127
            jr c,isKey
noKey:      ld a," "
isKey:      ld (TEXT + 9 * 40 + 32),a
            ld hl,(mouseX)
            ld de,TEXT + 11 * 40 + 8
            call decimal
            ld a,(mouseY)
            ld l,a
            ld h,0
            ld de,TEXT + 11 * 40 + 14
            call decimal
            ld a,(wheel)
            ld de,TEXT + 11 * 40 + 24
            call signed
            ld hl,sticks
            ld de,TEXT + 15 * 40 + 6
            call stickLines
            ld de,TEXT + 15 * 40 + 26
            call stickLines
            ld hl,state                     ; How many of each are left
            ld b,80
            ld de,TEXT + 23 * 40 + 17
            call left
            ld b,8
            ld de,TEXT + 23 * 40 + 23
            call left
            ld b,32
            ld de,TEXT + 23 * 40 + 30
            call left
            ld b,32
            ld de,TEXT + 23 * 40 + 37
left:       ld c,0                          ; Count those that are shown, and not seen.
leftLoop:   ld a,(hl)
            or a
            jr nz,leftNext
            push de
            ld de,ITEMS
            add hl,de
            ld a,(hl)
            or a
            sbc hl,de
            pop de
            cp HIDDEN
            jr z,leftNext
            inc c
leftNext:   inc hl
            djnz leftLoop
            push hl
            ld l,c
            ld h,0
            dec de
            call decimal
            pop hl
            ret

stickLines: ld b,2                          ; Two sticks, then the triggers
stickLoop:  ld a,(hl)
            inc hl
            push de
            call signed
            inc de
            ld a,(hl)
            inc hl
            call signed
            pop de
            call nextLine
            djnz stickLoop
            inc de
            call trigger
            inc de
            inc de
trigger:    push hl
            ld l,(hl)
            ld h,0
            call decimal
            pop hl
            inc hl
            ret

nextLine:   push hl
            ld hl,40
            add hl,de
            ex de,hl
            pop hl
            ret

signed:     push hl                         ; A at DE, as -128 to 127
            ld l,a
            ld h,0
            ld c," "
            or a
            jp p,signedPlus
            neg
            ld l,a
            ld c,"-"
signedPlus: ld a,c
            ld (de),a
            inc de
            call decimal
            pop hl
            ret

decimal:    push bc                         ; HL at DE, three digits. DE is moved on.
            ld bc,-100
            call digit
            ld bc,-10
            call digit
            ld a,l
            add a,"0"
            ld (de),a
            inc de
            pop bc
            ret
digit:      ld a,"0" - 1
digitLoop:  inc a
            add hl,bc
            jr c,digitLoop
            sbc hl,bc
            ld (de),a
            inc de
            ret

hex:        push af                         ; A at DE
            rrca
            rrca
            rrca
            rrca
            call nibble
            pop af
nibble:     and 15
            add a,"0"
            cp "9" + 1
            jr c,nibbleOut
            add a,7
nibbleOut:  ld (de),a
            inc de
            ret

; *******************************************************************************************
;
;       The text that doesn't change : row, column, text, 0
;
; *******************************************************************************************

titles:     defb 0,4,"KEYBOARD, MOUSE AND GAMEPAD TEST",0
            defb 9,20,"LAST KEY",0
            defb 11,0,"MOUSE X     Y     WHEEL",0
            defb 14,0,"PAD 1",0
            defb 14,20,"PAD 2",0
            defb 21,0,"HC",0
            defb 21,20,"HC",0
            defb 23,0,"STILL GREY  KEY     M     P1     P2",0
            defb 24,1,"CTRL-ESC ENDS IT",0
            defb HIDDEN

;
;       The items, in the order of the bits of "now". live.py reads their names from here.
;
items:
            defb 3,34,"=",0             ; The matrix, row 0
            defb 3,36,"BKS",0
            defb 5,36,"'",0
            defb 7,19,"RETURN",0
            defb 5,33,";",0
            defb 6,31,".",0
            defb 8,0,"INS",0
            defb 8,14,"DEL",0
            defb 3,31,"-",0             ; The matrix, row 1
            defb 6,34,"/",0
            defb 3,28,"0",0
            defb 4,32,"P",0
            defb 5,30,"L",0
            defb 6,28,",",0
            defb 9,0,"UP",0
            defb 9,13,"RIGHT",0
            defb 3,25,"9",0             ; The matrix, row 2
            defb 4,29,"O",0
            defb 5,27,"K",0
            defb 6,25,"M",0
            defb 6,22,"N",0
            defb 5,24,"J",0
            defb 9,8,"LEFT",0
            defb 9,3,"DOWN",0
            defb 3,22,"8",0             ; The matrix, row 3
            defb 4,26,"I",0
            defb 3,19,"7",0
            defb 4,23,"U",0
            defb 5,21,"H",0
            defb 6,19,"B",0
            defb 8,4,"HOME",0
            defb 8,18,"END",0
            defb 3,16,"6",0             ; The matrix, row 4
            defb 4,20,"Y",0
            defb 5,18,"G",0
            defb 6,16,"V",0
            defb 6,13,"C",0
            defb 5,15,"F",0
            defb 8,9,"PGUP",0
            defb 8,22,"PGDN",0
            defb 3,13,"5",0             ; The matrix, row 5
            defb 4,17,"T",0
            defb 3,10,"4",0
            defb 4,14,"R",0
            defb 5,12,"D",0
            defb 6,10,"X",0
            defb 7,26,"PAUSE",0
            defb HIDDEN                 ; Print Screen, which is the menu's
            defb 3,7,"3",0              ; The matrix, row 6
            defb 4,11,"E",0
            defb 5,9,"S",0
            defb 6,7,"Z",0
            defb 7,8,"SPACE",0
            defb 5,6,"A",0
            defb 7,14,"MENU",0
            defb 4,0,"TAB",0
            defb 3,4,"2",0              ; The matrix, row 7
            defb 4,8,"W",0
            defb 3,1,"1",0
            defb 4,5,"Q",0
            defb 6,0,"SHIFT",0
            defb 5,0,"CTRL",0
            defb 7,0,"ALT",0
            defb 7,4,"WIN",0
            defb 2,0,"F1",0             ; The function keys (seen in the buffer)
            defb 2,3,"F2",0
            defb 2,6,"F3",0
            defb 2,9,"F4",0
            defb 2,12,"F5",0
            defb 2,15,"F6",0
            defb 2,18,"F7",0
            defb 2,21,"F8",0
            defb 2,24,"F9",0
            defb 2,27,"F10",0
            defb 2,31,"F11",0
            defb 2,35,"F12",0
            defb HIDDEN
            defb HIDDEN
            defb HIDDEN
            defb HIDDEN
            defb 12,0,"LEFT",0          ; The mouse
            defb 12,12,"RIGHT",0
            defb 12,5,"MIDDLE",0
            defb 12,18,"MOVED",0
            defb 12,24,"WHEEL",0
            defb HIDDEN
            defb HIDDEN
            defb HIDDEN
            defb 18,0,"A",0             ; Pad 1 : its buttons
            defb 18,2,"B",0
            defb 18,4,"X",0
            defb 18,6,"Y",0
            defb 19,0,"VIEW",0
            defb 19,10,"GUIDE",0
            defb 19,5,"MENU",0
            defb 18,14,"LS",0
            defb 18,17,"RS",0
            defb 18,8,"LB",0
            defb 18,11,"RB",0
            defb 20,0,"UP",0
            defb 20,3,"DOWN",0
            defb 20,8,"LEFT",0
            defb 20,13,"RIGHT",0
            defb 19,16,"SHR",0
            defb 21,15,"R",0            ; Hand controller 1 : the disc, and K1 to K6
            defb 21,17,"D",0
            defb 21,16,"L",0
            defb 21,18,"U",0
            defb 21,3,"1",0
            defb 21,5,"2",0
            defb 21,7,"3",0
            defb 21,9,"4",0
            defb 21,11,"5",0
            defb 21,13,"6",0
            defb 15,0,"LEFT",0          ; Pad 1 : sticks and triggers
            defb 16,0,"RIGHT",0
            defb 17,0,"TRIG",0
            defb HIDDEN
            defb HIDDEN
            defb HIDDEN
            defb 18,20,"A",0            ; Pad 2 : its buttons
            defb 18,22,"B",0
            defb 18,24,"X",0
            defb 18,26,"Y",0
            defb 19,20,"VIEW",0
            defb 19,30,"GUIDE",0
            defb 19,25,"MENU",0
            defb 18,34,"LS",0
            defb 18,37,"RS",0
            defb 18,28,"LB",0
            defb 18,31,"RB",0
            defb 20,20,"UP",0
            defb 20,23,"DOWN",0
            defb 20,28,"LEFT",0
            defb 20,33,"RIGHT",0
            defb 19,36,"SHR",0
            defb 21,35,"R",0            ; Hand controller 2 : the disc, and K1 to K6
            defb 21,37,"D",0
            defb 21,36,"L",0
            defb 21,38,"U",0
            defb 21,23,"1",0
            defb 21,25,"2",0
            defb 21,27,"3",0
            defb 21,29,"4",0
            defb 21,31,"5",0
            defb 21,33,"6",0
            defb 15,20,"LEFT",0         ; Pad 2 : sticks and triggers
            defb 16,20,"RIGHT",0
            defb 17,20,"TRIG",0
            defb HIDDEN
            defb HIDDEN
            defb HIDDEN

now:        ds 11,0                         ; 8 of the matrix, 2 of function keys, 1 of the mouse,
pads:       ds 8,0                          ; and 4 for each pad
sticks:     ds 12,0                         ; Each pad's left X and Y, right X and Y, and triggers
lastKey:    defb 0
mouseX:     defw 0
mouseY:     defb 0
wheel:      defb 0
hadMouse:   defb 0
