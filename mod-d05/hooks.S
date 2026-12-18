#include "stock_values.h"
#include "stock_replay.inc"

.text
.globl d05_key_hook
d05_key_hook:
    move.l 8(%sp),-(%sp)
    move.l 8(%sp),-(%sp)
    jsr d05_key
    addq.l #8,%sp
    tst.l %d0
    beq.s 1f
    rts
1:  jmp STOCK_KEY_TARGET

.globl d05_rx_hook
d05_rx_hook:
    /* Stock MIDI dispatcher args: message, length, input route. */
    move.l 12(%sp),-(%sp)
    move.l 12(%sp),-(%sp)
    move.l 12(%sp),-(%sp)
    jsr d05_receive
    lea 12(%sp),%sp
    tst.l %d0
    beq.s 1f
    rts
1:  stock_bytes 0x400636a0, 6
    jmp 0x400636a6

.globl d05_din_dispatch_hook
d05_din_dispatch_hook:
    /* Stock DIN dispatcher args: message, length, route. D0 indexes A2. */
    cmpi.l #8,%d0
    beq.s 2f
    cmpi.l #9,%d0
    beq.s 2f
    cmpi.l #11,%d0
    beq.s 2f
    cmpi.l #14,%d0
    bne.s 1f
2:  move.l %d0,-(%sp)
    move.l 16(%sp),-(%sp)
    move.l 16(%sp),-(%sp)
    move.l 16(%sp),-(%sp)
    jsr d05_external_midi
    lea 12(%sp),%sp
    move.l (%sp)+,%d1
    tst.l %d0
    bne.s 3f
    move.l %d1,%d0
1:  stock_bytes 0x40063954, 4
    jmp (%a0)
3:  rts

.globl d05_tick_hook
d05_tick_hook:
    jsr d05_service
    jmp STOCK_TICK_TARGET

.globl d05_encoder_hook
d05_encoder_hook:
    move.l 8(%sp),%a0
    /* The stock dispatch samples the matching encoder push into +20. */
    mvz.b 20(%a0),%d0
    move.l %d0,-(%sp)
    move.l 16(%a0),-(%sp)
    move.l 12(%a0),-(%sp)
    jsr d05_encoder
    lea 12(%sp),%sp
    tst.l %d0
    beq.s 1f
    rts
1:  jmp STOCK_ENCODER_TARGET

/* Physical piano key call sites. The stock view has already calculated
   octave, pitch and velocity. Preserve its original arguments on fallthrough. */
.globl d05_piano_on_hook
d05_piano_on_hook:
    jsr d05_piano_on
    tst.l %d0
    bne.s 1f
    jsr STOCK_PIANO_ON_TARGET
1:  stock_bytes 0x400ba5d4, 4
    jmp 0x400ba5d8

.globl d05_piano_off_hook
d05_piano_off_hook:
    jsr d05_piano_off
    tst.l %d0
    bne.s 1f
    jsr STOCK_PIANO_OFF_TARGET
1:  stock_bytes 0x400ba5e2, 2
    jmp 0x400ba5e4

.globl stock_voice_reader
stock_voice_reader:
#ifdef D05_WITH_WAVE
    /* Only the ordinary record path reaches this trampoline. Mirror 0010's
       conv_gate before replaying the stock prologue. */
    .globl wave_voice_reader
wave_voice_reader:
    movem.l 4(%sp),%a0-%a1
    move.l %a0,%d0
    beq.s 1f
    move.l %a1,%d0
    beq.s 1f
    moveq #6,%d0
    cmp.l 4(%a1),%d0
    bne.s 1f
    move.l 232(%a1),224(%a0) /* Words 102–103, including the limit bit. */
1:
#endif
    stock_bytes 0x40008530, 8
    jmp 0x40008538

.globl stock_voice_writer
stock_voice_writer:
    stock_bytes 0x40008ee4, 8
    jmp 0x40008eec

.globl stock_project_reader
stock_project_reader:
    stock_bytes 0x40010d7c, 8
    jmp 0x40010d84

.globl stock_project_reset
stock_project_reset:
    stock_bytes 0x40015f6a, 8
    jmp 0x40015f72
