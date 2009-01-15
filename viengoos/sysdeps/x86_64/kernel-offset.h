/* kernel-offset.h - The offset between the kernel load and link address.
   Copyright (C) 2007 Tom Bachmann <e_mc_h2@web.de>

   This file is part of the GNU Hird.

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License along
   with this program; if not, write to the Free Software Foundation, Inc.,
   51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA. */

#ifndef X86_64_KERNEL_OFFSET_H
#define X86_64_KERNEL_OFFSET_H X86_64_KERNEL_OFFSET_H

/* this is included from asm, linker script and c files, so we cannot use
   the ul suffix (unconditionally) */

#if ASM
#define KERNEL_OFFSET 0xffffffff80000000
//#define VDSO_BASE     0xffffffff7fe00000
#else
#define KERNEL_OFFSET 0xffffffff80000000ul
#define KERNEL_OFFSET_ASM 0xffffffff80000000
//#define VDSO_BASE     0xffffffff7fe00000ul
#endif


/* KBASE_L is the lowest address that we reserve for the kernel.
   This reserves the highest entry in the pml4 (highest level page table).
   The sign extension is necessary for the address be valid. */
#define SIGN_EXTENSION (((1ul << 16) - 1) << 48)
#define KBASE_L ((511 * 512 * (1ul << 30 /* GB */)) | SIGN_EXTENSION)


/* We implement a static split. This means we map all physical memory
   into the kernel address space, starting from PHYS_OFFSET. */
#define PHYS_OFFSET KBASE_L

#endif
