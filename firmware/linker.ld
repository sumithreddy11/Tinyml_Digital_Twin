ENTRY(Reset_Handler)


/* ============================================================
 * Stack
 * ============================================================ */

_estack = ORIGIN(RAM) + LENGTH(RAM);


/* ============================================================
 * STM32F446RE Memory
 *
 * Flash : 512 KB
 * SRAM  : 128 KB
 * ============================================================ */

MEMORY
{
    /*
     * First 256 bytes (0x20000000-0x200000FF) of SRAM are reserved for
     * TinyML Digital Twin telemetry registers.
     *
     * Telemetry:
     *   0x20000000 TWIN_STATUS
     *   0x20000004 TWIN_ALLOC_STATUS
     *   0x20000008 TWIN_INVOKE_STATUS
     *   0x2000000C TWIN_INPUT_BYTES
     *   0x20000010 TWIN_OUTPUT_VALUE
     *   0x20000014 TWIN_ERROR_CODE
     *
     * Memory telemetry lives at 0x20000020-0x20000087 (see main.cc).
     * Firmware RAM therefore begins at 0x20000100.
     */

    FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 512K
    RAM   (rwx) : ORIGIN = 0x20000100, LENGTH = 0x1FF00
}

/* ============================================================
 * Sections
 * ============================================================ */

SECTIONS
{
    /* --------------------------------------------------------
     * Interrupt Vector Table
     * -------------------------------------------------------- */

    .isr_vector :
    {
        . = ALIGN(4);

        KEEP(*(.isr_vector))

        . = ALIGN(4);

    } > FLASH


    /* --------------------------------------------------------
     * Program code + read-only data
     * -------------------------------------------------------- */

    .text :
    {
        . = ALIGN(4);

        *(.text)
        *(.text*)

        *(.rodata)
        *(.rodata*)

        . = ALIGN(4);

        _etext = .;

    } > FLASH


    /* --------------------------------------------------------
     * Initialized data
     * -------------------------------------------------------- */

    _sidata = LOADADDR(.data);

    .data :
    {
        . = ALIGN(4);

        _sdata = .;

        *(.data)
        *(.data*)

        . = ALIGN(4);

        _edata = .;

    } > RAM AT > FLASH


    /* --------------------------------------------------------
     * Uninitialized data
     * -------------------------------------------------------- */

    .bss :
    {
        . = ALIGN(4);

        _sbss = .;

        *(.bss)
        *(.bss*)
        *(COMMON)

        . = ALIGN(4);

        _ebss = .;

    } > RAM


    /* --------------------------------------------------------
     * Stack watermark region
     *
     * NOLOAD means:
     *
     *   - SRAM is reserved
     *   - it does NOT occupy Flash
     *   - it does NOT have a Flash initialization image
     *
     * The firmware initializes it at runtime.
     * -------------------------------------------------------- */

    _end = .;

    .stack_watermark (NOLOAD) :
    {
        . = ALIGN(4);

        _sstack_watermark = .;

        KEEP(*(.stack_watermark))

        . = ALIGN(4);

        _estack_watermark = .;

    } > RAM
}
