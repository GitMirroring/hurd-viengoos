/* gdt.c - GDT code for the x86_64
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

#include "gdt.h"
#include "tss.h"


typedef struct __attribute__((__packed__))
{
  uintptr_t limit_l : 16; /* ignored */
  uintptr_t base_l  : 24; /*    "    */
  uintptr_t a       : 1;  /*    "    */
  uintptr_t r_w     : 1;  /*    "    (r for code, w for data) */
  uintptr_t c_e     : 1;  /* conforming (code), ignored (e) for data */
  uintptr_t type_h  : 1;  /* 1 for code, 0 for data */
  uintptr_t s       : 1;  /* must be 1 */
  uintptr_t dpl     : 2;  /* ignored for data */
  uintptr_t p       : 1;  /* present (should be 1) */
  uintptr_t limit_h : 4;  /* ignored */
  uintptr_t avl     : 1;  /*    "    */
  uintptr_t l       : 1;  /* long (code), ignored for data */
  uintptr_t d       : 1;  /* mbz if l == 1 (code), ignored for data */
  uintptr_t g       : 1;  /* ignored */
  uintptr_t base_h  : 8;  /*    "    */
} segdesc_t;


static void
segdesc_init_code (segdesc_t* s, int dpl)
{
  s -> c_e    = 0; /* non-conforming */
  s -> type_h = 1; /* code */
  s -> s = 1;      /* user segment */
  s -> dpl = dpl;
  s -> p = 1;
  s -> l = 1;
  s -> d = 0;

  return;
}

static void
segdesc_init_stack (segdesc_t* s, int dpl)
{
  s -> r_w = 1;
  s -> type_h = 0;
  s -> s = 1;
  s -> p = 1;
  s -> dpl = dpl;

  return;
}

/* gdt layout to allow syscall/sysret
   THE ORDER IS IMPORTANT! if you change here, change gdt_init and
   SEGSEL_* as well. */
static struct __attribute__((__packed__))
{
  segdesc_t invalid;

  segdesc_t code_sys;
  segdesc_t stack_sys;

  segdesc_t stack_user;
  segdesc_t code_user;

  x86_64_sysdesc_t tss;
} __attribute__((__aligned__(8))) gdt;


void
gdt_init ()
{
  memset (&gdt, 0, sizeof (gdt));
  segdesc_init_code (&gdt.code_sys, 0);
  segdesc_init_stack (&gdt.stack_sys, 0);
  segdesc_init_stack (&gdt.stack_user, 3);
  segdesc_init_code (&gdt.code_user, 3);
  sysdesc_init_tss  (&gdt.tss);

  /* load gdt address */
  x86_64_pseudosel_t p = {sizeof (gdt), (uintptr_t) &gdt};
  asm volatile ("lgdt %0" :: "m"(p));

  /* initialize segment registers to null that are not used in access checks
     anyway */
  asm ("mov %0, %%ds" :: "r" (SEGSEL_NULL));
  asm ("mov %0, %%es" :: "r" (SEGSEL_NULL));
  asm ("mov %0, %%fs" :: "r" (SEGSEL_NULL));
  asm ("mov %0, %%gs" :: "r" (SEGSEL_NULL));
  asm ("mov %0, %%ss" :: "r" (SEGSEL_STACK_SYS)); /* could equally well
                                                     be zero */

  /* enable syscall/sysret */
  uintptr_t efer = x86_64_rdmsr (X86_64_MSR_EFER);
  efer |= X86_64_EFER_SCE;
  x86_64_wrmsr (X86_64_MSR_EFER, efer);

  /* on syscall, star.call_selector -> cs and
                 (start.call_selector + 8) -> ss
     on sysret, (star.ret_selector + 16) -> cs, and
                (star.ret_selector + 8)  -> ss */
  x86_64_star_set (SEGSEL_CODE_SYS, SEGSEL_STACK_SYS | SEG_PL_USER);

  /* set syscall entry point XXX TODO */
  extern void syscall_entry (void);
  x86_64_wrmsr (X86_64_MSR_LSTAR, (uintptr_t)&syscall_entry);

  /* set sfmask (on syscall, for any 1 bit in sfmask, the corresponding
     rfl bit is cleared to 0 */
  /* We do not bother to disable interrupts on kernel entry.  */
  x86_64_wrmsr (X86_64_MSR_SFMASK, X86_64_RFL_IF);
}
