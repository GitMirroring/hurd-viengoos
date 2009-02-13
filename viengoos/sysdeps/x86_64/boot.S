/* boot.S - Startup code for amd64.
   Copyright (C) 2006, 2007 Tom Bachmann  <e_mc_h2@web.de>

   This file is part of the GNU Hird.

   The GNU Hird is free software; you can redistribute it and/or
   modify it under the terms of the GNU General Public License as
   published by the Free Software Foundation; either version 2, or (at
   your option) any later version.

   The GNU Hird is distributed in the hope that it will be useful, but
   WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software
   Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111, USA. */

#define ASM	1
#include "../generic/multiboot.h"

        .code32

        .section .multiboot_header, "ax"
        .align 4
        .long MULTIBOOT_HEADER_MAGIC
        .long MULTIBOOT_HEADER_FLAGS
        .long -(MULTIBOOT_HEADER_MAGIC + MULTIBOOT_HEADER_FLAGS)

        /* The boot stack.  */
        .align 16
boot_stack_begin:
        .skip 4096
boot_stack_end:

        .section .low
        .global _start
_start:
        /* Load the stack pointer.  */
        leal    boot_stack_end, %esp

        /* reset EFLAGS (necessary?) */
        pushl   $0
        popfl

        /* call highlevel code */
        pushl   %ebx /* push pointer to multiboot info structure */
        pushl   %eax /* push magic value */
        call    cmain32

        /* not reached */
loop:   hlt
        jmp     loop

        .code64
        .global _start64i
_start64i:
        /* cmain32 will jump here to activate a 64 bit code segment.
           From here, we call _start64.  cmain32 can't do that because
           _start64 lives above the 32-bit addressable virutal address
	   space for a 32-bit code segment. */
        jmp     _start64 /* XXX why not jmpq? */
