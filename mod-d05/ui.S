#include "stock_replay.inc"

    .text
    .globl ui_hook
ui_hook:
    /* 0x40095cd0 original frame. A3 receives the UI object as in stock. */
    stock_bytes 0x40095cd0, 12

    tst.b d05_panel_mode
    bne.s .Leditor
    tst.b d05_kit_menu
    bne.s .Leditor
    tst.b d05_sound_menu_active
    bne.s .Lstock
    tst.b d05_cv_browser_active
    bne.s .Lstock
    tst.b d05_active
    beq.s .Lstock
    jsr d05_editor_draws
    tst.l %d0
    beq.s .Lstock

 .Leditor:
    moveq #0,%d0
    move.b .Ldisplay_mode,%d0
    cmpi.l #1,%d0
    seq %d0
    andi.l #1,%d0
    move.l %d0,-(%sp)
    move.l 32(%a3),-(%sp)
    jsr d05_redraw_editor
    addq.l #8,%sp
    tst.l %d0
    beq.s .Lreturn
    moveq #1,%d0
.Lflush:
    move.b %d0,.Ldisplay_mode
    jsr 0x4007333a
    move.l %d0,0x4092efcc
.Lreturn:
    jmp 0x40095d6c

.Lstock:
    tst.b .Ldisplay_mode
    beq.s .Ldirty_test
    clr.b .Ldisplay_mode
    move.l 32(%a3),%d0
    beq.s .Ldirty_test
    /* Force the native compositor itself to replace the D-05 frame. */
    move.l %d0,%a0
    move.b #1,32(%a0)
.Ldirty_test:
    jmp 0x40095cdc

    .bss
.Ldisplay_mode:
    .space 1
