.setcpu "6502"
.autoimport on

.importzp c_sp
.import _main
.export _nmi_count
.import _vram_head
.import _vram_tail
.import _vram_addr_hi
.import _vram_addr_lo
.import _vram_tile

.segment "BSS"
_nmi_count: .res 1

.segment "HEADER"
    .byte "NES",$1a
    .byte $02
    .byte $01
    .byte $01
    .byte $00
    .byte $00,$00,$00,$00
    .byte $00,$00,$00,$00

.segment "STARTUP"
.proc Reset
    sei
    cld
    ldx #$ff
    txs
    lda #$00
    sta $2000
    sta $2001
wait_vblank_1:
    bit $2002
    bpl wait_vblank_1
wait_vblank_2:
    bit $2002
    bpl wait_vblank_2
    lda #$ff
    sta c_sp
    lda #$07
    sta c_sp+1
    jsr _main
hang:
    jmp hang
.endproc

.proc Nmi
    pha
    txa
    pha
    tya
    pha

    lda $2002
    ldx _vram_tail
    ldy #4
@vram_loop:
    cpx _vram_head
    beq @vram_done
    lda _vram_addr_hi,x
    sta $2006
    lda _vram_addr_lo,x
    sta $2006
    lda _vram_tile,x
    sta $2007
    inx
    txa
    and #$0f
    tax
    dey
    bne @vram_loop
@vram_done:
    stx _vram_tail
    lda #$00
    sta $2005
    sta $2005
    inc _nmi_count
    pla
    tay
    pla
    tax
    pla
    rti
.endproc

.proc Irq
    rti
.endproc

.segment "VECINFO"
    .word Nmi
    .word Reset
    .word Irq

.segment "CHARS"
    .incbin "character.chr"
