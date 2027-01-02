/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * This linker script puts:
 * - read only data and code (.text, .rodata, .eh_*) in flash
 * - stacks, heap and sections .data and .bss in the internal ram
 * - the external ram (if available) is not used.
 */

/*
 * The main stack is used for interrupt handling by the kernel.
 *
 * *** Readme ***
 * This linker script places the main stack (used by the kernel for interrupts)
 * at the bottom of the ram, instead of the top. This is done for two reasons:
 *
 * - as an optimization for microcontrollers with little ram memory. In fact
 *   the implementation of malloc from newlib requests memory to the OS in 4KB
 *   block (except the first block that can be smaller). This is probably done
 *   for compatibility with OSes with an MMU and paged memory. To see why this
 *   is bad, consider a microcontroller with 8KB of ram: when malloc finishes
 *   up the first 4KB it will call _sbrk_r asking for a 4KB block, but this will
 *   fail because the top part of the ram is used by the main stack. As a
 *   result, the top part of the memory will not be used by malloc, even if
 *   available (and it is nearly *half* the ram on an 8KB mcu). By placing the
 *   main stack at the bottom of the ram, the upper 4KB block will be entirely
 *   free and available as heap space.
 *
 * - In case of main stack overflow the cpu will fault because access to memory
 *   before the beginning of the ram faults. Instead with the default stack
 *   placement the main stack will silently collide with the heap.
 * Note: if increasing the main stack size also increase the ORIGIN value in
 * the MEMORY definitions below accordingly.
 */

/*
 * NOTE:in spite of what is written above, this linker script puts the main stack
 * on top of the RAM because, otherwise, the on-board bootloader refuses to
 * start the executable image.
 */
_main_stack_size = 0x00000200;                     /* main stack = 512Bytes */
_main_stack_top  = 0x20010000;
ASSERT(_main_stack_size   % 8 == 0, "MAIN stack size error");

_heap_end = _main_stack_top - _main_stack_size;    /* end of available ram  */


/* identify the Entry Point  */
ENTRY(_Z13Reset_Handlerv)

/* specify the memory areas  */
MEMORY
{
    flash(rx) : ORIGIN = 0x4000,     LENGTH = 0x7B800
    ram(wx)   : ORIGIN = 0x1FFF0000, LENGTH = 128K
}

/* now define the output sections  */
SECTIONS
{
    . = 0;

    /* .text section: code goes to flash */
    .text :
    {
        /* Startup code must go at address 0 */
        KEEP(*(.isr_vector))

        /* The excluded files run from RAM, see .data */
        *(EXCLUDE_FILE(*src_kiss_fft.c.o *src_kiss_fftr.c.o *src_quantise.c.o
                       *src_sine.c.o *lib_a-ef_pow.o *lib_a-wf_pow.o
                       *lib_a-sf_finite.o *lib_a-ef_sqrt.o *lib_a-wf_sqrt.o
                       *lib_a-ef_rem_pio2.o *lib_a-kf_cos.o *lib_a-kf_sin.o
                       *lib_a-sf_cos.o *lib_a-sf_sin.o *M17_Demodulator.cpp.o
                       *M17_FrameDecoder.cpp.o *C6000_fmcopy.cpp.o) .text)
        *(EXCLUDE_FILE(*src_kiss_fft.c.o *src_kiss_fftr.c.o *src_quantise.c.o
                       *src_sine.c.o *lib_a-ef_pow.o *lib_a-wf_pow.o
                       *lib_a-sf_finite.o *lib_a-ef_sqrt.o *lib_a-wf_sqrt.o
                       *lib_a-ef_rem_pio2.o *lib_a-kf_cos.o *lib_a-kf_sin.o
                       *lib_a-sf_cos.o *lib_a-sf_sin.o *M17_Demodulator.cpp.o
                       *M17_FrameDecoder.cpp.o *C6000_fmcopy.cpp.o) .text.*)
        *(.gnu.linkonce.t.*)
        /* these sections for thumb interwork? */
        *(.glue_7)
        *(.glue_7t)
        /* these sections for C++? */
        *(.gcc_except_table)
        *(.gcc_except_table.*)
        *(.ARM.extab*)
        *(.gnu.linkonce.armextab.*)

        . = ALIGN(4);
        /* .rodata: constant data */
        *(.rodata)
        *(.rodata.*)
        *(.gnu.linkonce.r.*)

        /* C++ Static constructors/destructors (eabi) */
        . = ALIGN(4);
        KEEP(*(.init))

        . = ALIGN(4);
        __miosix_init_array_start = .;
        KEEP (*(SORT(.miosix_init_array.*)))
        KEEP (*(.miosix_init_array))
        __miosix_init_array_end = .;

        . = ALIGN(4);
        __preinit_array_start = .;
        KEEP (*(.preinit_array))
        __preinit_array_end = .;

        . = ALIGN(4);
        __init_array_start = .;
        KEEP (*(SORT(.init_array.*)))
        KEEP (*(.init_array))
        __init_array_end = .;

        . = ALIGN(4);
        KEEP(*(.fini))

        . = ALIGN(4);
        __fini_array_start = .;
        KEEP (*(.fini_array))
        KEEP (*(SORT(.fini_array.*)))
        __fini_array_end = .;

        /* C++ Static constructors/destructors (elf)  */
        . = ALIGN(4);
        _ctor_start = .;
        KEEP (*crtbegin.o(.ctors))
        KEEP (*(EXCLUDE_FILE (*crtend.o) .ctors))
        KEEP (*(SORT(.ctors.*)))
        KEEP (*crtend.o(.ctors))
       _ctor_end = .;

        . = ALIGN(4);
        KEEP (*crtbegin.o(.dtors))
        KEEP (*(EXCLUDE_FILE (*crtend.o) .dtors))
        KEEP (*(SORT(.dtors.*)))
        KEEP (*crtend.o(.dtors))
    } > flash

    /* .ARM.exidx is sorted, so has to go in its own output section.  */
    __exidx_start = .;
    .ARM.exidx :
    {
        *(.ARM.exidx* .gnu.linkonce.armexidx.*)
    } > flash
    __exidx_end = .;

	/* .data section: global variables go to ram, but also store a copy to
       flash to initialize them */
    .data : ALIGN(8)
    {
        _data = .;
        /*
         * Code of the busiest loops: at 120MHz the flash needs five clock
         * cycles per access, too slow to decode speech in real time. At the
         * start of the RAM it is on the code bus, with no wait states.
         */
        /* Codec2 */
        *src_kiss_fft.c.o(.text .text.*)
        *src_kiss_fftr.c.o(.text .text.*)
        *src_quantise.c.o(.text .text.*)
        *src_sine.c.o(.text .text.*)
        /* The math functions it calls the most */
        *lib_a-ef_pow.o(.text .text.*)
        *lib_a-wf_pow.o(.text .text.*)
        *lib_a-sf_finite.o(.text .text.*)
        *lib_a-ef_sqrt.o(.text .text.*)
        *lib_a-wf_sqrt.o(.text .text.*)
        *lib_a-ef_rem_pio2.o(.text .text.*)
        *lib_a-kf_cos.o(.text .text.*)
        *lib_a-kf_sin.o(.text .text.*)
        *lib_a-sf_cos.o(.text .text.*)
        *lib_a-sf_sin.o(.text .text.*)
        /* M17 receive */
        *M17_Demodulator.cpp.o(.text .text.*)
        *M17_FrameDecoder.cpp.o(.text .text.*)
        *C6000_fmcopy.cpp.o(.text .text.*)
        *(.data)
        *(.data.*)
        *(.gnu.linkonce.d.*)
        . = ALIGN(8);
        _edata = .;
    } > ram AT > flash
    _etext = LOADADDR(.data);

    /* .bss section: uninitialized global variables go to ram */
    _bss_start = .;
    .bss :
    {
        *(.bss)
        *(.bss.*)
        *(.gnu.linkonce.b.*)
        . = ALIGN(8);
    } > ram
    _bss_end = .;

    _end = .;
    PROVIDE(end = .);
}
