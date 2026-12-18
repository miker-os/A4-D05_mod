#include "stock_replay.inc"

.section .loader,"ax"
.globl loader
loader:
    /* The stock startup just copied both SRAM images. Recover its zero padding
       before entering the original DDR BSS clear. */
    lea 0x40236c24,%a0
    lea 0x4260fb10,%a1
    move.l #payload_words,%d0
1:  move.l (%a0)+,(%a1)+
    subq.l #1,%d0
    bne.s 1b
    lea 0x80001c24,%a0
    move.l #payload_words,%d0
2:  clr.l (%a0)+
    subq.l #1,%d0
    bne.s 2b
    /* The second stock SRAM image also ends in zero padding. */
    lea 0x4023eb4c,%a0
    lea panel_start,%a1
    move.l #panel_words,%d0
5:  move.l (%a0)+,(%a1)+
    subq.l #1,%d0
    bne.s 5b
    lea 0x8000a6a4,%a0
    move.l #panel_words,%d0
6:  clr.l (%a0)+
    subq.l #1,%d0
    bne.s 6b
    lea bss_start,%a0
    move.l #bss_words,%d0
3:  clr.l (%a0)+
    subq.l #1,%d0
    bne.s 3b
    stock_bytes 0x40000e1c, 8
    jmp 0x40000e24

