/* Replay position-independent instructions from the verified local MAIN OS.
   Callers branch explicitly when the original used a PC-relative branch. */
.macro stock_bytes address, size
    .incbin "stock/section_3_MAIN_OS.bin", \address - 0x40000400, \size
.endm
