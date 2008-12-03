/* x86_64.h - The x86_64 architecture.
   Copyright (C) 2006, 2007 Marcus Brinkmann  <marcus@gnu.org>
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

#ifndef X86_64_X86_64_H
#define X86_64_X86_64_H X86_64_X86_64_H
#include <stdbool.h>
#include <stdint.h>

/* XXX move somewhere better? */
typedef unsigned long word_t;
#define ATTR_INLINE	__attribute__((__always_inline__))
#define ATTR_PACKED	__attribute__((__packed__))


/* rfl (3.1.7) */
#define X86_64_RFL_IF  (1 << 9)


/* read the time stamp counter */
static inline uint64_t
ATTR_INLINE
x86_64_rdtsc (void)
{
  uint64_t eax, edx;
  asm volatile ("rdtsc" : "=a" (eax), "=d" (edx));
  return eax | edx << 32;
}


/* The supported privilege levels.  These are used as requested,
   current and descriptor privilege levels.  */
#define X86_64_PL0	(0)
#define X86_64_PL1	(1)
#define X86_64_PL2	(2)
#define X86_64_PL3	(3)


/* system segment descriptor */
typedef struct ATTR_PACKED
{
  word_t limit_l : 16;
  word_t base_l  : 24;
  word_t type    : 4;
  word_t mbz1    : 1;
  word_t dpl     : 2;
  word_t p       : 1;
  word_t limit_h : 4;
  word_t avl     : 1;
  word_t ignored : 2;
  word_t g       : 1;
  word_t base_m  : 8;

  word_t base_h  : 32;
  word_t reserved_ign1 : 8;
  word_t mbz2    : 5;
  word_t reserved_ign2 : 19;
} x86_64_sysdesc_t;

/* system segment descriptor types */
#define X86_64_SYSDESC_TYPE_LDT       0x2
#define X86_64_SYSDESC_TYPE_AVL_TSS   0x9
#define X86_64_SYSDESC_TYPE_BUSY_TSS  0xb
#define X86_64_SYSDESC_TYPE_CALL_GATE 0xc
#define X86_64_SYSDESC_TYPE_INT_GATE  0xe
#define X86_64_SYSDESC_TYPE_TRAP_GATE 0xf


/* descriptor registers (tr, [lgi]dtr) */
typedef struct ATTR_PACKED
{
  uint16_t size;
  uint64_t address;
} x86_64_pseudosel_t;


/* cr0 (3.1.1) */

/* Monitor Coprocessor.  */
#define X86_64_CR0_MP	(1 << 1)

/* Emulation.  */
#define X86_64_CR0_EM	(1 << 2)

/* Set or clear the flags FLAGS in CR0.  */
static inline void
ATTR_INLINE
x86_64_load_cr0 (word_t flags, bool enable)
{
  word_t cr0;

  asm volatile ("movq %%cr0, %[cr0]"
		: [cr0] "=r" (cr0));
  if (enable)
    cr0 |= flags;
  else
    cr0 &= ~flags;

  asm volatile ("movq %[cr0], %%cr0"
		: : [cr0] "r" (cr0));
}


/* cr4 (3.1.3) */

/* Page Global Enable.  */
#define X86_64_CR4_PGE	(1 << 7)

/* Set or clear the flags FLAGS in CR4.  */
static inline void
ATTR_INLINE
x86_64_load_cr4 (word_t flags, bool enable)
{
  word_t cr4;

  asm volatile ("movq %%cr4, %[cr4]"
		: [cr4] "=r" (cr4));
  if (enable)
    cr4 |= flags;
  else
    cr4 &= ~flags;

  asm volatile ("movq %[cr4], %%cr4"
		: : [cr4] "r" (cr4));
}


/* model specific registers */
#define X86_64_MSR_EFER   0xc0000080
#define X86_64_MSR_STAR   0xc0000081
#define X86_64_MSR_LSTAR  0xc0000082
#define X86_64_MSR_CSTAR  0xc0000083
#define X86_64_MSR_SFMASK 0xc0000084

/* these msrs can be used to set 64 bit base addresses of gs and fs */
#define X86_64_MSR_FSBASE 0xc0000100
#define X86_64_MSR_GSBASE 0xc0000101


/* functions to access model specific registers */
static inline word_t
ATTR_INLINE
x86_64_rdmsr (uint32_t msr)
{
  uint64_t eax, edx;
  asm volatile ("rdmsr" : "=a" (eax), "=d" (edx)
		        : "c" (msr));
  return eax | edx << 32;
}


static inline void
ATTR_INLINE
x86_64_wrmsr (uint32_t msr, word_t v)
{
  uint64_t eax = v, edx = v >> 32;
  asm volatile ("wrmsr" :: "a" (eax), "d" (edx), "c"(msr));
}


/* efer - extended feature enable register (3.1.8) */
#define X86_64_EFER_SCE (1 << 0)  /* system call extensions */
#define X86_64_EFER_LMA (1 << 10) /* long mode active */


/* STAR (6.1.1) */
static inline void
ATTR_INLINE
x86_64_star_set (word_t call_selector, word_t ret_selector)
{
  x86_64_wrmsr (X86_64_MSR_STAR, ret_selector << 48 | call_selector << 32);
}

#endif
