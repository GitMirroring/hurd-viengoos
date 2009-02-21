/* pic.c - pic code for x86_64
   Copyright (C) 2007 Tom Bachmann <e_mc_h2@web.de>
   Copyright (C) 2006 Marcus Brinkmann  <marcus@gnu.org>
             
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

/* FIXME: This should be somehow moved to platform, as it is basically the
          same as on ia32. */

#if HAVE_CONFIG_H
#include <config.h>
#endif

#include <string.h>
#include <sys/io.h>

#include "debug.h"
#include "pic.h"


typedef void (*irq_handler_t) (int irq);
static irq_handler_t handlers[PIC_NUM_IRQS];


/* The first free user IRQ is 0x20, below is reserved for CPU
   exceptions.  */
#define IRQ_COUNT		(16)

#define PIC_I8259_MASTER	(0x20)
#define PIC_I8259_SLAVE		(0xa0)

/* FIXME: There are a bunch of magic constants related to PIC_I8259
   below that need symbolic names.  */
#define PIC_I8259_EOI		(0x60)


/* initialize the pic. boot code. */
void
pic_init ()
{
  /* clear out all handlers */
  memset (&handlers, 0, sizeof (handlers));

  /* ICW1: 0x10 | NEED_ICW4 | CASCADE_MODE | EDGE_TRIGGERED  */
  outb (0x11, PIC_I8259_MASTER);

  /* ICW2: 8086 mode IRQ vector base, PIN0->IRQ_BASE  */
  outb (IRQ_BASE, PIC_I8259_MASTER + 1);

  /* ICW3: Slave list.  */
  outb ((1 << 2), PIC_I8259_MASTER + 1);

  /* ICW4: 8086_MODE | NORMAL_EOI | NONBUFFERED_MODE | NOT_SFN_MODE  */
  outb (0x01, PIC_I8259_MASTER + 1);

  /* OCW1: Initial mask.  */
  outb (0xff, PIC_I8259_MASTER + 1);

  /* ICW1: 0x10 | NEED_ICW4 | CASCADE_MODE | EDGE_TRIGGERED  */
  outb (0x11, PIC_I8259_SLAVE);

  /* ICW2: 8086 mode IRQ vector base, PIN0->IRQ_BASE  */
  outb (IRQ_BASE + 8, PIC_I8259_SLAVE + 1);

  /* ICW3: Slave ID.  */
  outb (2, PIC_I8259_SLAVE + 1);

  /* ICW4: 8086_MODE | NORMAL_EOI | NONBUFFERED_MODE | NOT_SFN_MODE  */
  outb (0x01, PIC_I8259_SLAVE + 1);

  /* OCW1: Initial mask: All IRQs disabled.  */
  outb (0xff, PIC_I8259_SLAVE + 1);

  /* Now enable the slave IRQ on the master.  */
  irq_unmask (INT_IRQ2);
}


/* Register the IRQ handler HANDLER for IRQ number IRQ_NO. */
bool
irq_register (int irq_no, void (*handler) (int))
{
  irq_no -= IRQ_BASE;

  if (irq_no < 0 || irq_no >= IRQ_COUNT)
    {
      debug (0, "Attempt to register handler for invalid IRQ: %d", irq_no);
      return false;
    }

  handlers[irq_no] = handler;
  return true;
}


/* Unmask the interrupt IRQ_NO.  */
void
irq_unmask (int irq_no)
{
  uint16_t base;
  uint8_t mask;

  irq_no -= IRQ_BASE;
  if (irq_no < 0 || irq_no > 15)
    {
      debug (0, "Ignore unmask request for invalid IRQ number %i\n", irq_no);
      return;
    }

  if (irq_no < 8)
    base = PIC_I8259_MASTER;
  else
    {
      base = PIC_I8259_SLAVE;
      irq_no -= 8;
    }

  mask = inb (base + 1);
  mask &= ~(1 << irq_no);
  outb (mask, base + 1);
}

/* Mask the interrupt IRQ_NO.  */
void
irq_mask (int irq_no)
{
  uint16_t base;
  uint8_t mask;

  irq_no -= IRQ_BASE;
  if (irq_no < 0 || irq_no > 15)
    {
      debug (0, "Ignore mask request for invalid IRQ number %i\n", irq_no);
      return;
    }

  if (irq_no < 8)
    base = PIC_I8259_MASTER;
  else
    {
      base = PIC_I8259_SLAVE;
      irq_no -= 8;
    }

  mask = inb (base + 1);
  mask |= (1U << irq_no);
  outb (mask, base + 1);
}


/* Acknowledge the interrupt IRQ_NO.  */
void
irq_ack (int irq_no)
{
  irq_no -= IRQ_BASE;
  if (unlikely (irq_no < 0 || irq_no > 15))
    {
      debug (0, "Ignore ack request for invalid IRQ number %i\n", irq_no);
      return;
    }

  if (irq_no < 8)
    outb (PIC_I8259_EOI | irq_no, PIC_I8259_MASTER);
  else
    {
      irq_no -= 8;
      outb (PIC_I8259_EOI | irq_no, PIC_I8259_SLAVE);
      /* Acknowledge the slave IRQ in the master.  */
      outb (PIC_I8259_EOI | 2, PIC_I8259_MASTER);
    }
}

/* handle an incomming irq */
void
pic_handle_irq (struct interrupt_context *t)
{
  int num = t -> num;
  num -= IRQ_BASE;

  if (num < 0 || num > 15)
    panic ("cannot handle irq %i", num);

  if (handlers[num] == 0)
    {
      printf ("Spurious irq %d\n", num);
      irq_ack (t->num);
    }
  else
    handlers[num] (num);
}


/* official interfaces */

void
arch_irq_mask (int irq_no)
{
  irq_mask (irq_no + IRQ_BASE);
}

void
arch_irq_unmask (int irq_no)
{
  irq_unmask (irq_no + IRQ_BASE);
}

void
arch_irq_ack (int irq_no)
{
  irq_ack (irq_no + IRQ_BASE);
}
