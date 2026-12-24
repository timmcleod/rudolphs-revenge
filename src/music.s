; Music player. Runs once per frame from wait_frame, never from the NMI, so
; it can swap banks safely. Sound effects borrow a channel by setting
; sfx_lock[channel] to a number of frames; the music picks up again after.

.import song_table, period_lo, period_hi
.import _level_bank
.export _music_tick, _play_music, _music_song, _sfx_lock

BANK_SELECT = $8000
BANK_DATA = $8001
MUSIC_BANK = 6
VIBRATO_VOICE = 2

.segment "ZEROPAGE"
ptr:         .res 2
streams:     .res 8         ; where each channel is in its pattern

.segment "BSS"
_music_song: .res 1         ; 0 = silence
_sfx_lock:   .res 4
starting:    .res 1
speed:       .res 1
rows:        .res 1
voice:       .res 2
order:       .res 2
patterns:    .res 2
position:    .res 1         ; in the order list
row:         .res 1
wait:        .res 1         ; frames until the next step
note:        .res 4
left:        .res 4         ; steps left of the current note
age:         .res 4         ; frames since it started
last_hi:     .res 4         ; last high period written; rewriting it clicks
low:         .res 1
line_start:  .res 8         ; where each channel's line began

.segment "RODATA"
; Volume over time, one entry per 2 frames, holding the last.
envelopes:
    .byte 9,8,7,6,5,4,4,3,3,2,2,2,1,1,1,0         ; pluck
    .byte 2,3,4,5,6,6,6,6,5,5,5,5,4,4,4,3         ; soft
    .byte 7,8,8,7,7,6,6,6,6,6,6,6,5,5,5,5         ; lead
    .byte 10,8,7,6,5,5,4,4,3,3,3,2,2,2,1,1        ; bell
    .byte 9,9,8,6,4,3,3,2,2,2,2,2,2,2,2,2         ; stab
    .byte 1,2,2,3,3,3,3,3,3,3,3,3,3,3,2,2         ; pad
duties:
    .byte $70, $B0, $70, $30, $70, $B0
vibrato:
    .byte 0, 1, 1, 0, 0, $FF, $FF, 0
; Drums: kick, snare, hat, crash, tom
drum_period:
    .byte 0, $0E, $05, $01, $07, $0B
drum_volume:
    .byte 0, 11, 9, 4, 12, 9
drum_fade:                  ; frames per volume step, as a shift
    .byte 0, 0, 0, 0, 2, 1
registers:
    .byte 0, 4, 8, 12

.segment "CODE"

; void __fastcall__ play_music(unsigned char song): no effect if playing
_play_music:
    cmp _music_song
    beq @done
    sta _music_song
    lda #1
    sta starting
    lda #$30                ; quiet everything the effects are not using
    ldx _sfx_lock
    bne :+
    sta $4000
:   ldx _sfx_lock+1
    bne :+
    sta $4004
:   ldx _sfx_lock+3
    bne :+
    sta $400C
:   lda #$80
    sta $4008
    sta $400B
@done:
    rts

_music_tick:
    lda _music_song
    bne @playing
    ldx #3                  ; still count effects down
:   lda _sfx_lock,x
    beq :+
    dec _sfx_lock,x
:   dex
    bpl :--
    rts
@playing:
    lda #6
    sta BANK_SELECT
    lda #MUSIC_BANK
    sta BANK_DATA
    lda starting
    beq :+
    jsr start_song
:   dec wait
    bne :+
    jsr next_step
:   ldx #0
    jsr play_pulse
    ldx #1
    jsr play_pulse
    jsr play_triangle
    jsr play_drums
    ldx #3
:   inc age,x
    bne :+
    dec age,x               ; stop at 255
:   dex
    bpl :--
    lda #6
    sta BANK_SELECT
    lda _level_bank
    sta BANK_DATA
    rts

start_song:
    lda #0
    sta starting
    sta position
    sta row
    lda _music_song
    asl a
    tax
    lda song_table-2,x
    sta ptr
    lda song_table-1,x
    sta ptr+1
    ldy #0
    lda (ptr),y
    sta speed
    iny
    lda (ptr),y
    sta rows
    iny
    lda (ptr),y
    sta voice
    iny
    lda (ptr),y
    sta voice+1
    iny
    lda (ptr),y
    sta order
    iny
    lda (ptr),y
    sta order+1
    iny
    lda (ptr),y
    sta patterns
    iny
    lda (ptr),y
    sta patterns+1
    lda #1
    sta wait
    ldx #3
:   lda #0
    sta note,x
    lda #$FF
    sta last_hi,x
    dex
    bpl :-
    rts

next_step:
    lda speed
    sta wait
    lda row
    bne @steps
    ; Find the next pattern, looping at the end of the order list.
    lda order
    sta ptr
    lda order+1
    sta ptr+1
    ldy position
    lda (ptr),y
    cmp #$FF
    bne :+
    ldy #0
    sty position
    lda (ptr),y
:   inc position
    asl a                   ; 8 bytes per pattern
    asl a
    asl a
    clc
    adc patterns
    sta ptr
    lda patterns+1
    adc #0
    sta ptr+1
    ldy #7
:   lda (ptr),y
    sta streams,y
    sta line_start,y
    dey
    bpl :-
    lda #0
    ldx #3
:   sta left,x
    dex
    bpl :-
@steps:
    ldx #3
@channel:
    lda left,x
    bne @held
    txa
    asl a
    tax
    lda (streams,x)
    cmp #$FF                ; the line is short: play it again
    bne :+
    lda line_start,x
    sta streams,x
    lda line_start+1,x
    sta streams+1,x
    lda (streams,x)
:   pha
    jsr advance
    lda (streams,x)
    pha
    jsr advance
    txa
    lsr a
    tax
    pla
    sta left,x
    pla
    sta note,x
    lda #0
    sta age,x
@held:
    dec left,x
    dex
    bpl @channel
    inc row
    lda row
    cmp rows
    bne :+
    lda #0
    sta row
:   rts

advance:
    inc streams,x
    bne :+
    inc streams+1,x
:   rts

; Returns with carry set when a sound effect has channel X.
borrowed:
    lda _sfx_lock,x
    beq @free
    dec _sfx_lock,x
    lda #$FF
    sta last_hi,x
    sec
    rts
@free:
    clc
    rts

play_pulse:
    jsr borrowed
    bcs @done
    ldy registers,x
    lda note,x
    bne @sound
    lda #$30
    sta $4000,y
@done:
    rts
@sound:
    lda voice,x
    asl a
    asl a
    asl a
    asl a
    sta low
    lda age,x
    lsr a
    cmp #16
    bcc :+
    lda #15
:   ora low
    tay
    lda envelopes,y
    ldy voice,x
    ora duties,y
    ldy registers,x
    sta $4000,y
    lda note,x
    tay
    lda period_lo,y
    sta low
    lda voice,x
    cmp #VIBRATO_VOICE
    bne @steady
    lda age,x
    cmp #20
    bcc @steady
    lsr a
    lsr a
    and #7
    tay
    lda low
    beq @steady             ; no room to wobble without a carry
    cmp #$FF
    beq @steady
    clc
    adc vibrato,y
    sta low
@steady:
    lda note,x
    tay
    lda period_hi,y
    ldy registers,x
    pha
    lda low
    sta $4002,y
    pla
    cmp last_hi,x
    beq :+
    sta last_hi,x
    pha
    lda #$08                ; sweep off
    sta $4001,y
    pla
    ora #$F8
    sta $4003,y
:   rts

play_triangle:
    ldx #2
    jsr borrowed
    bcs @done
    ldy note+2
    bne :+
    lda #$80
    sta $4008
    sta $400B
    lda #$FF
    sta last_hi+2
@done:
    rts
:   lda #$FF
    sta $4008
    lda period_lo,y
    sta $400A
    lda period_hi,y
    cmp last_hi+2
    beq @done
    sta last_hi+2
    ora #$F8
    sta $400B
    rts

play_drums:
    ldx #3
    jsr borrowed
    bcs @done
    ldy note+3
    lda drum_fade,y
    tax
    lda age+3
:   dex
    bmi :+
    lsr a
    jmp :-
:   sta low
    lda drum_volume,y
    sec
    sbc low
    bcs :+
    lda #0
:   ora #$30
    sta $400C
    lda drum_period,y
    sta $400E
    lda age+3
    bne @done
    lda #$F8
    sta $400F
@done:
    rts
