/* tss.h - tss code declarations for x86_64
   Copyright (C) 2006 Tom Bachmann  <e_mc_h2@web.de>

   This file is part of the GNU Hird.

   The GNU Hird is free software; you can redistribute it and/or
   modify it under the terms of the GNU General Public License as
   published by the Free Software Foundation; either version 3, or (at
   your option) any later version.

   The GNU Hird is distributed in the hope that it will be useful, but
   WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software
   Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111, USA. */

#ifndef X86_64_TSS_H
#define X86_64_TSS_H X86_64_TSS_H

#include "x86-64.h"

typedef struct __attribute__((__packed__))
{
  uintptr_t reserved_ignored1 : 32;
  uintptr_t rsp0 : 64;
  uintptr_t rsp1 : 64;
  uintptr_t rsp2 : 64;
  uintptr_t reserved_ignored2 : 64;
  uintptr_t ist1 : 64;
  uintptr_t ist2 : 64;
  uintptr_t ist3 : 64;
  uintptr_t ist4 : 64;
  uintptr_t ist5 : 64;
  uintptr_t ist6 : 64;
  uintptr_t ist7 : 64;
  uintptr_t reserved_ignored3 : 64;
  uintptr_t reserved_ignored4 : 16;
  uintptr_t iomap_base : 16;
} tss_t;


void sysdesc_init_tss (x86_64_sysdesc_t* s);
void tss_init ();

/* set the tss.rsp0, i.e. the stack that will be loaded on an interrupt from
   userlevel */
void tss_set_stack (uintptr_t);

/* our stack */
#define STACK_SIZE 4096
extern char stack[STACK_SIZE];
#define STACK_ADDRESS (&stack + STACK_SIZE)

#endif
