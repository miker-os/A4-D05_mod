SECTIONS
{
  PROVIDE(loader_address = 0x40234860);
  .loader loader_address : {
    *(.loader)
    /* This padding is below the stock DDR clear and remains executable. */
    *(.save.text)
    . = ALIGN(2);
  }
  loader_words = (SIZEOF(.loader) + 3) / 4;
  loader_sram = 0x8000a6a4 + (loader_address - 0x4023eb4c);
  .payload 0x4260fb10 : {
    *(EXCLUDE_FILE (*d05_panel.c.o *panel_hooks.S.o *d05_project.c.o *d05_leds.c.o *d05_map.c.o) .text .text.* .rodata .rodata.* .data .data.*)
    . = ALIGN(4);
  }
  payload_words = SIZEOF(.payload) / 4;
  .panel_payload : {
    panel_start = .;
    *(.panel.text .panel.rodata)
    *d05_leds.c.o(.text .text.* .rodata .rodata.* .data .data.*)
    *d05_map.c.o(.text .text.* .rodata .rodata.* .data .data.*)
    *d05_panel.c.o(.text .text.* .rodata .rodata.* .data .data.*)
    *d05_project.c.o(.text .text.* .rodata .rodata.* .data .data.*)
    *panel_hooks.S.o(.text .text.* .rodata .rodata.* .data .data.*)
    . = ALIGN(4);
  }
  panel_words = SIZEOF(.panel_payload) / 4;
  .bss (NOLOAD) : {
    bss_start = .;
    *(.bss .bss.* COMMON)
    . = ALIGN(4);
    bss_end = .;
  }
  ASSERT(bss_end < 0x42620000, "D-05 companion BSS exceeds its allocation")
  bss_words = (bss_end - bss_start) / 4;
  /DISCARD/ : { *(.comment .note* .eh_frame*) }
}
