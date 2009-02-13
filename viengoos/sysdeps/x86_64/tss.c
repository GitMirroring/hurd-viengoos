/* tss.c - TSS code for the x86_64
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

#if HAVE_CONFIG_H
#include <config.h>
#endif

#include <string.h>

#include "tss.h"
#include "gdt.h"

/* not static, as it is referenced from syscall.c */
tss_t tss;

/* initialize a system descriptor to point to the tss. Boot code */
void
sysdesc_init_tss (x86_64_sysdesc_t* s)
{
  s -> limit_l = sizeof (tss_t);
  s -> type    = X86_64_SYSDESC_TYPE_AVL_TSS;
  s -> p       = 1;

  uintptr_t base = (uintptr_t)&tss;
  s -> base_l = base & 0xFFFFFF;
  s -> base_m = (base >> 24) & 0xFF;
  s -> base_h = (base >> 32) & 0xFFFFFFFF;
}

/* initialize the task switch segment. In long mode, most of the fields
   are ignored. Boot code. */
void
tss_init ()
{
  memset (&tss, 0, sizeof (tss));

  /* make sure all port accesses are disabled */
  tss.iomap_base = ((uintptr_t)&tss) + sizeof (tss);

  /* this is the default stack pointer for interrupts from user mode */
  int i;
  debug (0, "Setting stack address to %p (%p)", &stack_end, &i);
  tss.rsp0 = (uintptr_t) &stack_end;

  /* if the kernel can ever fault without a valid stack (e.g. in the
     fastpath), set the according fault vectors's ist field to a non-zero
     value and change the ist here */
#if 0
  tss.ist1 = tss.rsp0;
#endif

  /* load the tss selector into the task register */
  unsigned sel = SEGSEL_TSS;
  asm volatile ("ltr %0" :: "m"(sel));
}


void
tss_set_stack (uintptr_t address)
{
  tss.rsp0 = (uintptr_t)address;
}
