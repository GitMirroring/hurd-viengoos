/* idt.h - interrupt descriptor table declarations for x86_64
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

#ifndef X86_64_IDT_H
#define X86_64_IDT_H X86_64_IDT_H

#include "x86-64.h"


void idt_init ();


/* The number interrupts vectors necessary. Apic allows up to 256, so we'll
   use this number for sake defensive programming. */
#define NUM_INTERRUPT_VECTORS 256


/* the first interrupt vector number of the first irq */
#define IRQ_BASE 32

#define INT_IRQ0 (IRQ_BASE + 0)
#define INT_IRQ1 (IRQ_BASE + 1)
#define INT_IRQ2 (IRQ_BASE + 2)
#define INT_IRQ3 (IRQ_BASE + 3)
#define INT_IRQ4 (IRQ_BASE + 4)
#define INT_IRQ5 (IRQ_BASE + 5)
#define INT_IRQ6 (IRQ_BASE + 6)
#define INT_IRQ7 (IRQ_BASE + 7)
#define INT_IRQ8 (IRQ_BASE + 8)
#define INT_IRQ9 (IRQ_BASE + 9)
#define INT_IRQ10 (IRQ_BASE + 10)
#define INT_IRQ11 (IRQ_BASE + 11)
#define INT_IRQ12 (IRQ_BASE + 12)
#define INT_IRQ13 (IRQ_BASE + 13)
#define INT_IRQ14 (IRQ_BASE + 14)
#define INT_IRQ15 (IRQ_BASE + 15)

struct interrupt_context
{
  uintptr_t num;
  uintptr_t err;
  uintptr_t rip;
  uintptr_t cs;
  struct rflags rflags;
  uintptr_t rsp;
  uintptr_t ss;
};

#endif
