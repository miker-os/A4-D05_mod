#include "stock_values.h"
#include "stock_replay.inc"

    .text

    /* Native track-view page shortcuts. D4 is the button id minus PERF
       (0x30). Leave PERF, ARP, NOTE and their modifiers on stock dispatch.
       The editor handles its own page buttons before native dispatch. */
    .globl d05_stock_page_key
d05_stock_page_key:
    move.l %d4,%d0
    subq.l #3,%d0
    moveq #5,%d1
    cmp.l %d0,%d1
    bcs.s 1f
    stock_bytes 0x400baf0c, 10
    addq.l #4,%sp
    moveq #5,%d1
    cmp.l %d0,%d1
    beq.s 2f
1:  stock_bytes 0x400bffa0, 8
    jmp 0x400bffa8
2:  jmp 0x400bfed6

    /* The stock last-page getter has separate synth, FX and CV branches.
       Only in the CV branch, let legacy slots 21–28 reopen on NOTE (2). */
    .globl d05_stock_page_restore
d05_stock_page_restore:
    stock_bytes 0x400aac9a, 8
    move.l %d0,%d1
    subi.l #21,%d1
    cmpi.l #7,%d1
    bhi.s 1f
    moveq #2,%d0
1:  jmp 0x400aaca2

    /* Replace stock PEA <text>. Keep the string argument on the stock stack. */
    .globl d05_cv_name_push
d05_cv_name_push:
    jsr d05_cv_name
    move.l (%sp),%a0
    move.l %d0,(%sp)
    jmp (%a0)

    .macro push_text name,text
    .globl \name
\name:
    move.l (%sp),%a1
    move.l #\text,(%sp)
    jmp (%a1)
    .endm

    push_text d05_clear_label_push,d05_clear_label
    push_text d05_clear_question_push,d05_clear_question

    .globl d05_clear_confirm
d05_clear_confirm:
    move.l 8(%sp),4(%sp)
    jmp d05_panel_clear


    .globl stock_sound_copy
stock_sound_copy:
    stock_bytes 0x400496b4, 8
    jmp 0x400496bc

    .globl stock_pool_store
stock_pool_store:
    stock_bytes 0x400b0910, 8
    jmp 0x400b0918

    .globl d05_browser_yes_hook
d05_browser_yes_hook:
    move.l (%a2),-(%sp)
    jsr d05_browser_confirm
    addq.l #4,%sp
    tst.l %d0
    bne.s 2f
    stock_bytes 0x400461ce, 6
    bpl.s 1f
    move.l %a0,-(%sp)
    jsr d05_browser_load_blocked
    addq.l #4,%sp
    tst.l %d0
    bne.s 2f
    jmp 0x40046282
1:  jmp 0x400461d4
2:  jmp 0x40046494

    .globl d05_browser_track_hook
d05_browser_track_hook:
    cmpi.l #5,%d2
    bne.s 1f
    move.l (%a3),-(%sp)
    jsr d05_browser_confirm
    addq.l #4,%sp
    tst.l %d0
    beq.s 2f
    stock_bytes 0x4004df36, 10
1:
    move.l (%a3),-(%sp)
    jsr d05_browser_load_blocked
    addq.l #4,%sp
    tst.l %d0
    bne.s 2f
    jmp 0x4004de9c
2:  jmp 0x4004de30

    /* Reuse the stock indexer's sector read, including during Drive startup. */
    .globl d05_drive_index_type_hook
d05_drive_index_type_hook:
    clr.l -(%sp)
    tst.l %a5
    bne.s 1f
    move.l #0x4090d750,(%sp)
1:  move.l %d2,-(%sp)
    jsr d05_drive_index_type
    addq.l #8,%sp
    stock_bytes 0x4007144e, 6
    jmp 0x40071454

    .globl d05_sound_menu_label_hook
d05_sound_menu_label_hook:
    move.l #d05_tag,%d1
    jmp 0x400dd2a4

    .globl d05_card_tags_hook
d05_card_tags_hook:
    move.l -72(%fp),%d0
    add.l %a4,%d0
    addq.l #8,%d0
    addq.l #1,%d0
    move.l %d0,-(%sp)
    move.l %d3,-(%sp)
    move.l %d5,-(%sp)
    move.l %a2,-(%sp)
    jsr d05_card_tags
    lea 16(%sp),%sp
    tst.l %d0
    bne.s 1f
    stock_bytes 0x40045fee, 6
    jmp 0x40045ff4
1:  jmp 0x40046070

    .globl d05_compact_tags_hook
d05_compact_tags_hook:
    move.l %a2,-(%sp)
    move.l %a3,%d0
    add.l %fp,%d0
    move.l %d0,-(%sp)
    move.l %d2,-(%sp)
    move.l %d5,-(%sp)
    move.l (%a5),-(%sp)
    jsr d05_compact_tags
    lea 20(%sp),%sp
    tst.l %d0
    bne.s 1f
    stock_bytes 0x40046c00, 6
    jmp 0x40046c06
1:  jmp 0x40046d7c

    /* Start the stock filter tag loop with one synthetic row after CLEAR. */
    .globl d05_filter_rows_hook
d05_filter_rows_hook:
    stock_bytes 0x40048f8e, 6
    moveq #-1,%d6
    jmp 0x40048f94

    .globl d05_filter_label_hook
d05_filter_label_hook:
    move.l 4(%sp),%a1
    move.l (%a1),%a1
    tst.l 4(%a1)
    bpl.s 1f
    move.l %a0,-(%sp)
    clr.l -(%sp)
    pea (%sp)
    pea d05_filter_label
    move.l %a0,-(%sp)
    jsr 0x40167486
    lea 16(%sp),%sp
    move.l (%sp)+,%d0
    rts
1:  stock_bytes 0x40048ae0, 6
    jmp 0x40048ae6

    .globl d05_filter_toggle_hook
d05_filter_toggle_hook:
    tst.l %d1
    bmi.s 1f
    stock_bytes 0x40046f8a, 6
    jmp 0x40046f90
1:  bchg #0,2026(%a0)
    jmp 0x40046f90

    .globl d05_filter_tick_hook
d05_filter_tick_hook:
    tst.l %d1
    bmi.s 1f
    stock_bytes 0x40046fc0, 6
    jmp 0x40046fc6
1:  tst.b 2026(%a1)
    jmp 0x40046fc6

    .globl d05_filter_clear_hook
d05_filter_clear_hook:
    clr.b 2026(%a1)
    stock_bytes 0x40046de2, 6
    jmp 0x40046de8

    .globl d05_filter_init_hook
d05_filter_init_hook:
    clr.b 2026(%a2)
    stock_bytes 0x40049986, 8
    jmp 0x4004998e

    .globl d05_filter_indicator_hook
d05_filter_indicator_hook:
    tst.b 2026(%a0)
    bne.s 1f
    stock_bytes 0x40046e26, 4
    beq.s 2f
1:  jmp 0x40046e32
2:  jmp 0x40046e2c

    .globl d05_filter_drive_hook
d05_filter_drive_hook:
    move.l %d3,-(%sp)
    move.l %a2,-(%sp)
    jsr d05_filter_excludes
    addq.l #8,%sp
    tst.l %d0
    bne.s 1f
    stock_bytes 0x40049dde, 4
    bne.s 2f
    jmp 0x40049de4
1:  jmp 0x40049eda
2:  jmp 0x40049df4

    .globl d05_filter_pool_hook
d05_filter_pool_hook:
    move.l %d3,-(%sp)
    move.l %a2,-(%sp)
    jsr d05_filter_excludes
    addq.l #8,%sp
    tst.l %d0
    bne.s 1f
    stock_bytes 0x4004a03e, 6
    jmp 0x4004a044
1:  jmp 0x40049f00

d05_filter_label:
    .asciz "  D05"
    .even

    .globl d05_project_slot_read_gate
d05_project_slot_read_gate:
    stock_bytes 0x40070e6c, 4
    jsr d05_project_slot_read
    jmp 0x40070e74

    .globl d05_project_slot_write_gate
d05_project_slot_write_gate:
    jsr d05_project_slot_write
    stock_bytes 0x4007216e, 4
    jmp 0x40072172

    /* Append the native option after the Kit menu constructor's stock rows. */
    .globl d05_kit_menu_append_gate
d05_kit_menu_append_gate:
    move.l %a2,-(%sp)
    jsr d05_append_kit_option
    addq.l #4,%sp
    stock_bytes 0x400cc688, 10

    .globl d05_stock_kit_label
d05_stock_kit_label:
    link.w %fp,#-4
    move.l %a0,-(%sp)
    jsr d05_kit_label
    move.l (%sp)+,%a0
    pea -1(%fp)
    move.l %d0,-(%sp)
    move.l %a0,-(%sp)
    jsr 0x40167486
    move.l (%sp),%d0
    unlk %fp
    rts

    /* This native Kit load returned success, including reload of the same slot. */
    .globl d05_kit_reload_gate
d05_kit_reload_gate:
    jsr d05_kit_note_reload
    stock_bytes 0x4009b060, 6
    jmp 0x4009b066

    .globl d05_kit_loaded_notice
d05_kit_loaded_notice:
    jsr d05_kit_note_reload
    move.l (%sp),%a1
    move.l #STOCK_KIT_LOADED_TEXT,(%sp)
    jmp (%a1)

    .macro kit_save_notice name,stock
    .globl \name
\name:
    stock_bytes \stock, 6
    jsr d05_paired_save_text
    addq.l #4,%sp
    move.l (%sp),%a1
    move.l %d0,(%sp)
    jmp (%a1)
    .endm
    kit_save_notice d05_kit_short_save_notice,0x400c0136
    kit_save_notice d05_kit_save_notice,0x400cc9dc
