; Startup, NMI (vertical blank) handler, and hardware helpers.

.import _main, zerobss, copydata
.importzp sp
.export __STARTUP__ : absolute = 1
.exportzp _nmi_count, _frame_ready, _col_ready, _col_hi, _col_lo
.exportzp _scroll_lo, _ppu_ctrl, _ppu_mask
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

.segment "HEADER"
    .byte "NES", $1A
    .byte 2, 1          ; 2 x 16 KB PRG, 1 x 8 KB CHR
    .byte $01, $00      ; mapper 0, vertical mirroring (for horizontal scrolling)

.segment "ZEROPAGE"
_nmi_count:   .res 1
_frame_ready: .res 1    ; set by the game when a frame may be shown
_col_ready:   .res 1    ; set when col_tiles/col_attrs hold a pending column
_col_hi:      .res 1    ; nametable high byte ($20 or $24)
_col_lo:      .res 1    ; left tile column, 0-30, always even
_scroll_lo:   .res 1
_ppu_ctrl:    .res 1
_ppu_mask:    .res 1
pad:          .res 1

.segment "BSS"
_col_tiles:   .res 60   ; 30 left tiles, then 30 right tiles
_col_attrs:   .res 8

.segment "STARTUP"
reset:
    sei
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
    beq @done           ; game is running late: keep showing the last frame
    lda #0
    sta OAMADDR
    lda #$02
    sta OAMDMA
    lda _col_ready
    beq @scroll
    jsr _upload_column
    lda #0
    sta _col_ready
@scroll:
    bit PPUSTATUS
    lda _scroll_lo
    sta PPUSCROLL
    lda #0
    sta PPUSCROLL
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
    .addr nmi, reset, irq

.segment "CHARS"
    .incbin "build/tiles.chr"
