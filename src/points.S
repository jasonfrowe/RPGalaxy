; The inner loop of the galaxy: 6400 times a frame, so it's in assembly.
;
; void points_draw(uint8_t count)
;
; Each point is made from the one before it:
;   u = sin(i + y) + sin(4i + x),  v = cos(i + y) + cos(4i + x),  x = u + t,  y = v
; Then its 3x3 pixels are made brighter. The tables, made in galaxy.c, leave
; nothing to multiply. All of them begin on a page. About 350 cycles a point.

RW0   = 0xFFE4
ADDR0 = 0xFFE6
RW1   = 0xFFE8
ADDR1 = 0xFFEA

ROWS  = 180

.section .zp.bss,"aw",@nobits
.globl pt_i, pt_ri, pt_x, pt_y, pt_sx, pt_sy, pt_state, pt_shock, pt_edge, pt_core
pt_i:     .zero 1       ; i, as an angle: 256 is a full turn
pt_ri:    .zero 1       ; 4i
pt_x:     .zero 1       ; x and y, as angles
pt_y:     .zero 1
pt_sx:    .zero 1       ; Where the point is in the bitmap
pt_sy:    .zero 1
pt_state: .zero 1       ; 0 normal, 1 infected, 2 enriched
pt_shock: .zero 1       ; An explosion is going on
pt_edge:  .zero 2       ; What a pixel becomes: around the point
pt_core:  .zero 2       ; and in the middle
u_angle:  .zero 2       ; Pointers into the tables of 1025
u_screen: .zero 2
v_angle:  .zero 2
v_screen: .zero 2
u_low:    .zero 1
v_low:    .zero 1
count:    .zero 1

.section .text.points_draw,"ax",@progbits
.globl points_draw
points_draw:
    sta count
    lda #0
    sta u_angle
    sta u_screen
    sta v_angle
    sta v_screen

.Lpoint:
    clc
    lda pt_i
    adc pt_y
    tax                     ; i + y
    clc
    lda pt_ri
    adc pt_x
    tay                     ; 4i + x

    ; The sines are 0-512 here, so a sum is 0-1024, and the carry stays clear
    clc
    lda sin_low,x
    adc sin_low,y
    sta u_low
    lda sin_high,x
    adc sin_high,y
    adc #>x_angle
    sta u_angle+1
    adc #5                  ; x_screen is 5 pages on
    sta u_screen+1
    lda cos_low,x
    adc cos_low,y
    sta v_low
    lda cos_high,x
    adc cos_high,y
    adc #>y_angle
    sta v_angle+1
    adc #5
    sta v_screen+1

    ldy u_low
    lda (u_angle),y
    sta pt_x
    lda (u_screen),y
    sta pt_sx
    tax
    ldy v_low
    lda (v_angle),y
    sta pt_y
    lda (v_screen),y
    sta pt_sy
    tay

    lda pt_shock
    beq .Lenemies
    jsr points_shock        ; In C
    ldx pt_sx
    ldy pt_sy

.Lenemies:
    lda enemy_x,x           ; A bit for each enemy that's near
    and enemy_y,y
    beq .Lgardeners
    lda #1
    sta pt_state
    lda #>(brighter+0x400)
    sta pt_edge+1
    lda #>(brighter+0x500)
    sta pt_core+1

.Lgardeners:
    lda gardener_x,x
    and gardener_y,y
    beq .Ldraw
    lda #2
    sta pt_state
    lda #>(brighter+0x600)
    sta pt_edge+1
    lda #>(brighter+0x700)
    sta pt_core+1

.Ldraw:
    dec pt_sx               ; The left one of the three
    ldx pt_sy
    dex
    cpx #ROWS               ; Also if it's above the top: that's 226-255
    bcs .Lrow2
    stx ADDR0+1
    stx ADDR1+1
    lda pt_sx
    sta ADDR0
    sta ADDR1
    ldy RW0
    lda (pt_edge),y
    sta RW1
    ldy RW0
    lda (pt_edge),y
    sta RW1
    ldy RW0
    lda (pt_edge),y
    sta RW1
.Lrow2:
    inx
    cpx #ROWS
    bcs .Lrow3
    stx ADDR0+1
    stx ADDR1+1
    lda pt_sx
    sta ADDR0
    sta ADDR1
    ldy RW0
    lda (pt_edge),y
    sta RW1
    ldy RW0
    lda (pt_core),y
    sta RW1
    ldy RW0
    lda (pt_edge),y
    sta RW1
.Lrow3:
    inx
    cpx #ROWS
    bcs .Lnext
    stx ADDR0+1
    stx ADDR1+1
    lda pt_sx
    sta ADDR0
    sta ADDR1
    ldy RW0
    lda (pt_edge),y
    sta RW1
    ldy RW0
    lda (pt_edge),y
    sta RW1
    ldy RW0
    lda (pt_edge),y
    sta RW1
.Lnext:
    dec count
    beq .Ldone
    jmp .Lpoint
.Ldone:
    rts
