/* kernel.pre - A linker script for the amd64 architecture.  vim:ft=ld 
   Copyright (C) 2006, 2007 Marcus Brinkmann  <marcus@gnu.org>
   Copyright (C) 2007 Tom Bachmann  <e_mc_h2@web.de>   -*- LD-script -*-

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

OUTPUT_FORMAT("elf64-x86-64")

/* The load address of the boot part of the kernel image.  We map the
kernel code using a superpage.  As such, this should not cover the
first superpage, which includes very low memory with non-default
memory attributes, which interferes with tlb management.  */
boot_load_addr = 2M;

/* The alignment of the main part of the kernel image.  */
kernel_align = 4M;

/* The kernel is compiled with -mcmodel=kernel.  This requires that
the kernel run in the negative 2 GB of the address space.  */
base = 0xffffffff80000000;

/* Our entry point, which we need to force to include as nothing
   depends on it.  */
EXTERN(_start)
ENTRY(_start)

SECTIONS
{
  . = boot_load_addr;

  /* The boot sections are reclaimable once the system has started up
     and replaced the initial stack and page directory.  We mark this
     area by _boot_reclaim and _boot_reclaim_end.  */
  _boot_reclaim = .;

  /* this section contains all code that is executed before paging is
     enabled */
  .low :
  {
    _low = .;
    *(.multiboot_header)
    *(.low)
    *(.low.*)
    _elow = .;
  }

  . += base;

  .boot : AT (ADDR (.boot) - base)
   {
     _boot = .;
      *(.boot)
     _eboot = .;
   }

  /* The end of the reclaimable area.  See above comment to
     _boot_reclaim.  */
  _boot_reclaim_end = .;

  . = ALIGN(kernel_align);

  .text : AT (ADDR (.text) - base)
  {
    _kernel_proper_start = .;
    _text = .;
    *(.text)
    _etext = .;
  }

  . = ALIGN(kernel_align);

  .rodata : AT (ADDR (.rodata) - base)
  {
    _rodata = .;
    *(.rodata)
    _erodata = .;
  }

  . = ALIGN(kernel_align);

  /* We place the stack immediately after the rodata section to better
     catch overflows.  */
  .stack : AT (ADDR (.stack) - base)
  {
    stack = .;
    *(.stack)
    stack_end = .;
  }

  .data : AT (ADDR (.data) - base)
  {
    _data = .;
    *(.data)
    _edata = .;
  }

  .bss : AT (ADDR (.bss) - base)
  {
    _bss = .;
    *(.bss)
    *(COMMON)
    _ebss = .;
    _kernel_proper_end = .;
    _end = .;
  }
}

