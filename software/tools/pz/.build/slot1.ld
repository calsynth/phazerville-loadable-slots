/* Linker script template for a Phazerville slot app.
 * build_applet.py substitutes 0x60100000 and 0x8000 for the target slot.
 * Layout: 128-byte PzSlotHeader at slot base, then code + rodata.
 * Core symbols are resolved via --just-symbols=firmware.elf.
 */
MEMORY {
  SLOT (rx) : ORIGIN = 0x60100000, LENGTH = 0x8000
}

ENTRY(pz_slot_header)

SECTIONS {
  .pz_header : {
    KEEP(*(.pz_header))
  } > SLOT

  .text : {
    *(.text*)
    *(.rodata*)
    *(.flashmem*)
    *(.progmem*)
    . = ALIGN(4);
    __pz_init_start = .;
    KEEP(*(.init_array*))
    KEEP(*(.ctors))
    __pz_init_end = .;
    . = ALIGN(4);
  } > SLOT

  /* Slot apps may not carry mutable globals: instance state lives in
   * heap-allocated class members. Anything landing here fails the link. */
  .data : { *(.data*) } > SLOT
  .bss  : { *(.bss*) *(COMMON) } > SLOT

  /DISCARD/ : {
    *(.ARM.exidx*) *(.ARM.extab*) *(.ARM.attributes)
    *(.comment) *(.debug*)
  }
}

ASSERT(SIZEOF(.pz_header) == 128, "pz_slot_header missing or wrong size")
ASSERT(SIZEOF(.data) == 0, "slot apps must not have initialized mutable globals (.data)")
ASSERT(SIZEOF(.bss) == 0, "slot apps must not have zero-init mutable globals (.bss)")
