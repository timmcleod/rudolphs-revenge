; Startup, NMI (vertical blank) handler, and hardware helpers.

.import _main, zerobss, copydata
.importzp sp
.export __STARTUP__ : absolute = 1
.exportzp _nmi_count, _frame_ready, _col_ready, _col_hi, _col_lo
.exportzp _scroll_lo, _ppu_ctrl, _ppu_mask
.exportzp _fill_count, _fill_hi, _fill_lo, _fill_tile
.exportzp _spr_x, _spr_y, _spr_tile, _spr_attr
.export _begin_sprites, _draw8, _draw16, _draw16x8, _draw_cone, _end_sprites
.exportzp _cone_steps, _cone_left
.exportzp _scroll_y, _line_count, _line_hi, _line_lo, _light_ready, _light_hi, _light_lo
.export _light_attrs
.export _col_tiles, _col_attrs, _upload_column, _read_pad

PPUCTRL = $2000
PPUMASK = $2001
PPUSTATUS = $2002
OAMADDR = $2003
PPUSCROLL = $2005
PPUADDR = $2006
PPUDATA = $2007
OAMDMA = $4014
JOY1 = $4016

; MMC3 cartridge registers
BANK_SELECT = $8000
BANK_DATA = $8001
MIRRORING = $A000
IRQ_OFF = $E000

.segment "HEADER"
    .byte "NES", $1A
    .byte 8, 32         ; 8 x 16 KB PRG, 32 x 8 KB CHR
    .byte $41, $00      ; mapper 4 (MMC3), vertical mirroring

.segment "ZEROPAGE"
_nmi_count:   .res 1
_frame_ready: .res 1    ; set by the game when a frame may be shown
_col_ready:   .res 1    ; set when col_tiles/col_attrs hold a pending column
_col_hi:      .res 1    ; nametable high byte ($20 or $24)
_col_lo:      .res 1    ; left tile column, 0-30, always even
_scroll_lo:   .res 1
_ppu_ctrl:    .res 1
_ppu_mask:    .res 1
_fill_count:  .res 1    ; when not 0, draw this many copies of fill_tile
_fill_hi:     .res 1
_fill_lo:     .res 1
_fill_tile:   .res 1
_scroll_y:    .res 1
_line_count:  .res 1    ; when not 0, copy this many tiles from col_tiles
_line_hi:     .res 1
_line_lo:     .res 1
_light_ready: .res 1    ; set when light_attrs holds a pending strip
_light_hi:    .res 1
_light_lo:    .res 1    ; $C0-$C7
pad:          .res 1
_spr_x:       .res 2
_spr_y:       .res 1
_spr_tile:    .res 1
_spr_attr:    .res 1
_cone_steps:  .res 1
_cone_left:   .res 1
oam_next:     .res 1
oam_full:     .res 1
save_x:       .res 2
save_y:       .res 1
save_tile:    .res 1
part:         .res 1
parts:        .res 1
flip:         .res 1

.segment "BSS"
_col_tiles:   .res 60   ; 30 left tiles, then 30 right tiles
_col_attrs:   .res 8
_light_attrs: .res 8

; Only the last 8 KB is guaranteed to be in place at power-on, so start there
; and tell the cartridge to keep all of $C000-$FFFF fixed.
.segment "BOOT"
boot:
    sei
    lda #0
    sta BANK_SELECT
    jmp reset

.segment "STARTUP"
reset:
    cld
    ldx #$40
    stx $4017           ; no APU frame IRQ
    ldx #$FF
    txs
    inx
    stx PPUCTRL
    stx PPUMASK
    stx $4010
    bit PPUSTATUS
:   bit PPUSTATUS
    bpl :-
    txa
:   sta $0000,x         ; clear RAM
    sta $0100,x
    sta $0200,x
    sta $0300,x
    sta $0400,x
    sta $0500,x
    sta $0600,x
    sta $0700,x
    inx
    bne :-
:   bit PPUSTATUS
    bpl :-

    sta IRQ_OFF
    lda #0              ; vertical mirroring, for horizontal scrolling
    sta MIRRORING
    ldx #6              ; bank 0 (levels) at $8000
    stx BANK_SELECT
    sta BANK_DATA
    inx                 ; bank 1 (cutscenes) at $A000
    stx BANK_SELECT
    lda #1
    sta BANK_DATA

    lda #<$0800
    sta sp
    lda #>$0800
    sta sp+1
    jsr zerobss
    jsr copydata
    lda #$0F            ; enable pulse, triangle, noise
    sta $4015
    jmp _main

nmi:
    pha
    txa
    pha
    tya
    pha
    lda _frame_ready
    bne :+
    jmp @done           ; game is running late: keep showing the last frame
:
    lda #0
    sta OAMADDR
    lda #$02
    sta OAMDMA
    lda _col_ready
    beq @light
    jsr _upload_column
    lda #0
    sta _col_ready
    beq @fill
@light:
    lda _light_ready
    beq @line
    bit PPUSTATUS
    ldx #0
    stx _light_ready
:   lda _light_hi
    sta PPUADDR
    lda _light_lo
    sta PPUADDR
    clc
    adc #8
    sta _light_lo
    lda _light_attrs,x
    sta PPUDATA
    inx
    cpx #8
    bne :-
    beq @fill
@line:
    lda _line_count
    beq @fill
    ldx #0
    stx PPUCTRL
    bit PPUSTATUS
    lda _line_hi
    sta PPUADDR
    lda _line_lo
    sta PPUADDR
:   lda _col_tiles,x
    sta PPUDATA
    inx
    cpx _line_count
    bne :-
    lda #0
    sta _line_count
@fill:
    ldx _fill_count
    beq @scroll
    lda #0              ; advance one tile per write
    sta PPUCTRL
    bit PPUSTATUS
    lda _fill_hi
    sta PPUADDR
    lda _fill_lo
    sta PPUADDR
    lda _fill_tile
:   sta PPUDATA
    dex
    bne :-
    stx _fill_count
@scroll:
    bit PPUSTATUS
    lda _scroll_lo
    sta PPUSCROLL
    lda _scroll_y
    sta PPUSCROLL
    lda #0
    sta _frame_ready
    lda _ppu_ctrl
    sta PPUCTRL
    lda _ppu_mask
    sta PPUMASK
@done:
    inc _nmi_count
    pla
    tay
    pla
    tax
    pla
irq:
    rti

.segment "CODE"

; Writes one 16-pixel-wide column. Unrolled so it fits in vertical blank:
; about 850 cycles, plus 514 for sprite DMA, of the 2273 available.
_upload_column:
    lda #$04            ; advance 32 bytes (one row) per write
    sta PPUCTRL
    bit PPUSTATUS
    lda _col_hi
    sta PPUADDR
    lda _col_lo
    sta PPUADDR
.repeat 30, i
    lda _col_tiles+i
    sta PPUDATA
.endrepeat
    lda _col_hi
    sta PPUADDR
    lda _col_lo
    ora #1
    sta PPUADDR
.repeat 30, i
    lda _col_tiles+30+i
    sta PPUDATA
.endrepeat
    lda _col_lo
    lsr a
    lsr a
    ora #$C0
    tay                 ; low byte of the attribute address
    lda _col_hi
    ora #$03
    tax
.repeat 8, i
    stx PPUADDR
    sty PPUADDR
    lda _col_attrs+i
    sta PPUDATA
    tya
    clc
    adc #8
    tay
.endrepeat
    rts

_begin_sprites:
    lda #0
    sta oam_next
    sta oam_full
    rts

_draw8:
    lda _spr_x+1        ; not 0: off either side
    ora oam_full
    bne :+
    ldx oam_next
    lda _spr_y
    sta $0200,x
    lda _spr_tile
    sta $0201,x
    lda _spr_attr
    sta $0202,x
    lda _spr_x
    sta $0203,x
    txa
    clc
    adc #4
    sta oam_next
    bne :+
    inc oam_full
:   rts

_draw16x8:
    lda #2
    bne draw_parts
_draw16:
    lda #4
draw_parts:
    sta parts
    lda _spr_x
    sta save_x
    lda _spr_x+1
    sta save_x+1
    lda _spr_y
    sta save_y
    lda _spr_tile
    sta save_tile
    lda #0
    sta part
    bit _spr_attr       ; V = flip x, N = flip y
    bvc :+
    lda #1
:   bit _spr_attr
    bpl :+
    ora #2
:   sta flip
@next:
    lda part
    eor flip
    clc
    adc save_tile
    sta _spr_tile
    jsr _draw8
    lda part
    lsr a
    bcs @row
    lda save_x
    adc #8              ; carry is clear
    sta _spr_x
    lda save_x+1
    adc #0
    sta _spr_x+1
    jmp @more
@row:
    lda save_x
    sta _spr_x
    lda save_x+1
    sta _spr_x+1
    lda save_y
    clc
    adc #8
    sta _spr_y
@more:
    inc part
    lda part
    cmp parts
    bne @next
    lda save_y
    sta _spr_y
    lda save_tile
    sta _spr_tile
    rts

; The two edges of a guard's view: pairs of dashes, 16 pixels apart, that
; spread as they get farther away. Draws cone_steps pairs.
_draw_cone:
    lda _spr_y
    sta save_y
    ldy #0
@next:
    cpy _cone_steps
    bcs @done
    lda save_y
    sec
    sbc cone_spread,y
    sta _spr_y
    jsr _draw8
    lda save_y
    clc
    adc cone_spread,y
    sta _spr_y
    jsr _draw8
    lda _cone_left
    bne @left
    lda _spr_x
    clc
    adc #16
    sta _spr_x
    bcc @more
    inc _spr_x+1
    jmp @more
@left:
    lda _spr_x
    sec
    sbc #16
    sta _spr_x
    bcs @more
    dec _spr_x+1
@more:
    iny
    bne @next
@done:
    rts

cone_spread:
    .byte 3, 5, 8, 11, 13, 16, 19, 21

_end_sprites:
    lda oam_full
    bne @done
    ldx oam_next
    lda #$FF
:   sta $0200,x
    inx
    inx
    inx
    inx
    bne :-
@done:
    rts

; unsigned char read_pad(void): bit 7 = A ... bit 0 = Right
_read_pad:
    lda #1
    sta JOY1
    sta pad             ; the 1 falls out of the top after eight shifts
    lsr a
    sta JOY1
:   lda JOY1
    and #$03
    cmp #1              ; carry = pressed
    rol pad
    bcc :-
    lda pad
    ldx #0
    rts

.segment "VECTORS"
    .addr nmi, boot, irq

.segment "CHARS"
    .incbin "build/chr.bin"
