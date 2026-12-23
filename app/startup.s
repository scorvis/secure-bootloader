.syntax unified
.cpu cortex-m4
.thumb

/* Symbols exported by the linker script (.ld) */
.extern _estack
.extern _sidata
.extern _sdata
.extern _edata
.extern _sbss
.extern _ebss
.extern main

/* 1. The Vector Table (.isr_vector) - placed at 0x08000000 (or 0x08020000 for app) */
.section .isr_vector, "a", %progbits
.global g_pfnVectors
g_pfnVectors:
    .word _estack              /* Entry 0: Initial Main Stack Pointer (0x20020000) */
    .word Reset_Handler        /* Entry 1: Reset */
    .word Default_Handler      /* NMI */
    .word Default_Handler      /* HardFault */
    .word Default_Handler      /* MemManage */
    .word Default_Handler      /* BusFault */
    .word Default_Handler      /* UsageFault */
    .word 0, 0, 0, 0           /* Reserved */
    .word Default_Handler      /* SVCall */
    .word Default_Handler      /* DebugMonitor */
    .word 0                    /* Reserved */
    .word Default_Handler      /* PendSV */
    .word Default_Handler      /* SysTick */

/* 2. Reset_Handler - first code the CPU executes */
.section .text.Reset_Handler
.global Reset_Handler
.type Reset_Handler, %function
Reset_Handler:
    /* Copy .data initial values from Flash (_sidata) to SRAM (_sdata.._edata) */
    ldr r0, =_sdata
    ldr r1, =_edata
    ldr r2, =_sidata
    movs r3, #0
    b LoopCopyDataInit

CopyDataInit:
    ldr r4, [r2, r3]
    str r4, [r0, r3]
    adds r3, r3, #4

LoopCopyDataInit:
    adds r4, r0, r3
    cmp r4, r1
    bcc CopyDataInit

    /* Zero out .bss in SRAM (_sbss.._ebss) */
    ldr r2, =_sbss
    ldr r4, =_ebss
    movs r3, #0
    b LoopFillZerobss

FillZerobss:
    str r3, [r2]
    adds r2, r2, #4

LoopFillZerobss:
    cmp r2, r4
    bcc FillZerobss

    /* Jump into C main() */
    bl main

    /* If main() ever returns, trap here */
LoopForever:
    b LoopForever

/* 3. Catch-all handler for unused interrupts/faults */
.section .text.Default_Handler
.global Default_Handler
.type Default_Handler, %function
Default_Handler:
    b Default_Handler