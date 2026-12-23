#include "stock_replay.inc"

/* Treat the CV track as SEND MIDI enabled at the stock event preparation
   sites. Keep transport, duration, pitch, velocity, and channel routing in
   the Elektron scheduler, and replay the SEND MIDI checks on other tracks. */
.text
.globl d05_seq_midi_flag
d05_seq_midi_flag:
    cmpa.l #5,%a5
    beq.s 1f
    stock_bytes 0x40078446, 4
    beq.s 2f
1:  jmp 0x4007844c
2:  jmp 0x40078450

.globl d05_seq_transpose_flag
d05_seq_transpose_flag:
    cmpa.l #5,%a5
    beq.s 1f
    stock_bytes 0x40077fa4, 4
    beq.s 2f
1:  jmp 0x40077faa
2:  jmp 0x40077fae

.globl d05_live_note_on
d05_live_note_on:
    cmpi.l #5,%d2
    beq.s 1f
    stock_bytes 0x4006500c, 4
    beq.s 2f
1:  jmp 0x40065012
2:  jmp 0x40065050

.globl d05_live_note_off
d05_live_note_off:
    cmpi.l #5,%d2
    beq.s 1f
    stock_bytes 0x40064d60, 4
    beq.s 2f
1:  jmp 0x40064d66
2:  jmp 0x40064d8a

.section .panel.text,"ax"
/* The linker may place byte tables immediately before this input section. */
.balign 2
/* Latch the resolved TRK6 trig velocity as the sequencer consumes its
   event. Each lookahead slot stores the pattern index used by the stock
   ARP generator. Suppress the source MIDI note when that pattern has ARP. */
.globl d05_arp_original_trig
d05_arp_original_trig:
    stock_bytes 0x400fb91c, 4
    beq.s .Lseq_no_midi
    cmpi.l #5,%d5
    bne.s .Lseq_original
    btst #0,%d0
    beq.s .Lseq_original
    cmpi.l #3,%d6
    bcc.s .Lseq_original
    move.b -32(%a0),%d1
    move.b %d1,d05_arp_velocity
    move.l %d6,%d1
    mulu.w #10,%d1
    lea 0x426023ed,%a1
    mvzb (%a1,%d1.l),%d1
    move.l #94170,%d0
    muls.l %d0,%d1
    lea 0x409713d2,%a1
    tst.b (%a1,%d1.l)
    beq.s .Lseq_original
    bra.s .Lseq_no_midi
.Lseq_original:
    jmp 0x400fb922
.Lseq_no_midi:
    jmp 0x400fb8a8

/* At this point stock pitch selection, transpose and scale correction are
   complete. The 24-byte ARP result starts with the gate duration. Slot 3
   belongs to live ARP. Route that slot while a panel ARP key is held.
   Queue the stock 16-byte timed MIDI event, with a logical track index so
   the MIDI task resolves TRACK D05 CHANNEL and owns all release handling. */
.globl d05_arp_generated_note
d05_arp_generated_note:
    cmpi.l #5,%d2
    bne.s .Larp_continue
    cmpi.l #127,%d4
    bhi.s .Larp_continue
    lea -16(%sp),%sp
    movem.l %d0-%d1/%a0-%a1,(%sp)
    cmpa.l #0x425cca4c,%a2
    beq.s .Larp_live
    mvzb d05_arp_velocity,%d1
    bra.s .Larp_velocity
.Larp_live:
    tst.b d05_arp_held
    beq.s .Larp_restore
    mvzb d05_live_arp_velocity,%d1
.Larp_velocity:
    tst.b %d1
    beq.s .Larp_restore
    move.l %d1,-(%sp)
    jsr 0x4006f598
    move.l (%sp)+,%d1
    movea.l %d0,%a0
    move.b #1,(%a0)
    move.b %d1,10(%a0)
    move.l 0x425d5b04,%d1
    move.l %d1,4(%a0)
    move.b #5,8(%a0)
    move.b %d4,9(%a0)
    move.l (%a2),12(%a0)
    stock_bytes 0x400fba28, 16
.Larp_restore:
    movem.l (%sp),%d0-%d1/%a0-%a1
    lea 16(%sp),%sp
.Larp_continue:
    stock_bytes 0x400fc196, 6
    jmp 0x400fc19c

.bss
d05_arp_velocity:
    .space 1
