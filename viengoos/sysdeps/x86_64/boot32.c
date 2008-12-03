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

#if HAVE_CONFIG_H
#include <config.h>
#endif

#define KERNEL_OFFSET 0xffffffff80000000ul

typedef unsigned short u16;
typedef unsigned long u32;
typedef unsigned long long u64;


#define CR4_PAE (1 << 5)
#define CR0_PE (1 << 31)

#define MSR_EFER 0xC0000080
#define EFER_LME (1 << 8)


#define AL __attribute__ ((aligned (4096)))
static u64 pdir[512] AL; /* page directory, maps 1G (using large pages) */
static u64 pdp[512] AL;
static u64 pml4[512] AL;


#define PML4_HI ((KERNEL_OFFSET >> (9 + 9 + 21)) & 0x1ff)
#define PDP_HI ((KERNEL_OFFSET >> (9 + 21)) & 0x1ff)

#define PDIR_ATTR (1 /* present */ | 2 /* rw */ | (1 << 7) /* 2M pages */)
#define PDIR_ENTRY(base) (base | PDIR_ATTR)

#define PDP_ENTRY (((u64)(u32)&pdir) | (1 /* present */ | 2 /* rw */))
#define PML4_ENTRY (((u64)(u32)&pdp) | (1 /* present */ | 2 /* rw */))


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

  /*   b) setup (initial) PML4 (maps first 1G) */
  for (unsigned i = 0;i < 512;++i)
     pdir[i] = PDIR_ENTRY (i * 0x200000 /* 2 MB */);
  pdp[0] = PDP_ENTRY;
  pdp[PDP_HI] = PDP_ENTRY;
  pml4[0] = PML4_ENTRY;
  pml4[PML4_HI] = PML4_ENTRY;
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
       "ljmp %3, $_start64\n"      /* never returns */
       :: "r" (1 << 3),            /* entry 1 (not 0) in gdt */
          "D" (magic),
          "S" (addr),
          "i" (1 << 3));          /*           "            */
}
