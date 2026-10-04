.syntax unified
.cpu cortex-m4
.thumb

.global Reset_Handler
.global Default_Handler

.section .isr_vector, "a", %progbits
.type g_pfnVectors, %object

g_pfnVectors:
    .word _estack
    .word Reset_Handler

    .word Default_Handler
    .word Default_Handler
    .word Default_Handler
    .word Default_Handler
    .word Default_Handler
    .word Default_Handler
    .word Default_Handler
    .word Default_Handler
    .word Default_Handler
    .word Default_Handler
    .word Default_Handler
    .word Default_Handler
    .word Default_Handler
    .word Default_Handler

.text
.thumb_func

Reset_Handler:

    /* --------------------------------------------------------
       Enable Cortex-M4 FPU
       CPACR = 0xE000ED88
       CP10 + CP11 full access = 0x00F00000
       -------------------------------------------------------- */

    ldr r0, =0xE000ED88
    ldr r1, =0x00F00000
    str r1, [r0]

    dsb
    isb

    /* --------------------------------------------------------
       Copy .data from Flash to SRAM
       -------------------------------------------------------- */

    ldr r0, =_sidata
    ldr r1, =_sdata
    ldr r2, =_edata

copy_data:
    cmp r1, r2
    bge init_bss

    ldr r3, [r0], #4
    str r3, [r1], #4
    b copy_data

    /* --------------------------------------------------------
       Clear .bss
       -------------------------------------------------------- */

init_bss:
    ldr r1, =_sbss
    ldr r2, =_ebss
    movs r3, #0

zero_bss:
    cmp r1, r2
    bge call_main

    str r3, [r1], #4
    b zero_bss

    /* --------------------------------------------------------
       Start C++ application
       -------------------------------------------------------- */

call_main:
    bl main

hang:
    b hang

.thumb_func

Default_Handler:
    b Default_Handler