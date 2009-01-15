/* gdt.h - global descriptor table management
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

#ifndef X86_64_GDT_H
#define X86_64_GDT_H X86_64_GDT_H

#include "arch.h"
#include "x86-64.h"

/* set up the gdt. boot code. */
void gdt_init ();


/* tightly related to gdt layout, see gdt.c */
#define SEGSEL_NULL       0        /* invalid */
#define SEGSEL_CODE_SYS   (1 << 3 | SEG_PL_KERNEL)
#define SEGSEL_STACK_SYS  (2 << 3 | SEG_PL_KERNEL)
#define SEGSEL_STACK_USER (3 << 3 | SEG_PL_USER)
#define SEGSEL_CODE_USER  (4 << 3 | SEG_PL_USER)
#define SEGSEL_TSS        (5 << 3)


/* The kernel and user privilege levels.  */
#define SEG_PL_KERNEL	X86_64_PL0
#define SEG_PL_USER	X86_64_PL3

#endif
