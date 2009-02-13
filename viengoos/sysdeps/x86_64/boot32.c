/* boot32.c - 32 bit startup code for x86_64.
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

/* We don't have the run-time support to handle or report assertion
   failures.  Disable them.  */
#ifndef NCHECK
# define NCHECK
#endif
#ifndef NDEBUG
# define NDEBUG
#endif

#if HAVE_CONFIG_H
#include <config.h>
#endif

#include "page-tables.h"

/* We can't use <stdint.h>: we are compiling in 32-bit mode.  */
typedef unsigned short u16;
typedef unsigned long u32;
typedef unsigned long long u64;

build_assert (sizeof (u16) == 2);
build_assert (sizeof (u32) == 4);
build_assert (sizeof (u64) == 8);


#define CR4_PAE (1 << 5)
#define CR0_PE (1 << 31)

#define MSR_EFER 0xC0000080
#define EFER_LME (1 << 8)

/* Each pdir maps 1GB of memory.  */
static struct page_table pdir[2];
static struct page_table pdp;
static struct page_table pml4;

#define GDT_ENRTY_C_LIMIT (((((u64)1) << 16) - 1) \
                          | ((((u64)1) << 4) - 1) << 48)
#define GDT_ENTRY_C (GDT_ENRTY_C_LIMIT | ((u64)0xb) << 40 /* code seg */ \
                     | ((u64)1) << 44 /* s */ | ((u64)1) << 47 /* p */ \
                     | ((u64)1) << 55 /* g */ | ((u64)1) << 53 /* l */)
static u64 gdt[2] = {0 /* invalid, ignored */, GDT_ENTRY_C};


void
cmain32 (u32 magic, u32 addr)
{
  /* activate long mode (14.6.1) */
  /* (1. disable paging - multiboot guarantees it is disabled) */

  /* 2.a) enable PAE */
  u32 cr4;
  asm ("mov %%cr4, %0" : "=r" (cr4));
  cr4 |= CR4_PAE;
  asm ("mov %0, %%cr4" :: "r" (cr4));

  /*   b) setup (initial) page tables.  */

  /* We map the first two and the last 2GB of the virtual address
     space map to the first 2GB of physical ram.  Recall: the kernel
     runs in the top 2GB of the virtual address space as we compile
     with -mcmodel=kernel.  */
  int i, j;
  for (j = 0; j < sizeof (pdir) / sizeof (pdir[0]); j ++)
    {
      u64 base = j << (9 + 9 + 12);
      for (i = 0; i < PTES; i ++)
	pdir[j].entry[i] = pde (base + (i << (9 + 12)),
				false, MEM_RWX, true, false);

      pdp.entry[j] = pdpe ((uint64_t) (uint32_t) &pdir[j], false, MEM_RWX,
			   false, false);
      pdp.entry[ADDR_PDP_INDEX (KERNEL_OFFSET + base)] = pdp.entry[j];
    }

  pml4.entry[0] = pml4e ((uint64_t) (uint32_t) &pdp, false, MEM_RWX);
  pml4.entry[ADDR_PML4_INDEX (KERNEL_OFFSET)] = pml4.entry[0];

  asm ("mov %0, %%cr3" :: "r" (&pml4));

  /*   c) enable long mode (doesn't activate it) */
  u32 eax, edx;
  /* efer -> edx:eax */
  asm ("rdmsr" : "=d" (edx), "=a" (eax) : "c" (MSR_EFER));
  eax |= EFER_LME;

  /* edx:eax -> efer */
  asm ("wrmsr" :: "d" (edx), "a" (eax), "c" (MSR_EFER));

  /* 3. enable paging */
  u32 cr0;
  asm ("mov %%cr0, %0" : "=r" (cr0));
  cr0 |= CR0_PE;
  asm ("mov %0, %%cr0;jmp enabled;enabled:" :: "r" (cr0));

  /* setup (initial) gdt ... */
  struct
  {
     u16 s;
     u64 a;
  } __attribute__((packed)) reg = {sizeof (gdt), (u64)(u32) gdt};
  asm("lgdt %0" :: "m"(reg));

  /* ... and call arch_entry_h */
  asm ("mov %0, %%ds\n"            /* setup data segment */
       "ljmp %3, $_start64i\n"      /* never returns */
       :: "r" (1 << 3),            /* entry 1 (not 0) in gdt */
          "D" (magic),
          "S" (addr),
          "i" (1 << 3));          /*           "            */
}
