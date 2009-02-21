/* pic.h - programmable interrupt controller declarations
   Copyright (C) 2007 Tom Bachmann <e_mc_h2@web.de>
   Copyright (C) 2006 Marcus Brinkmann  <marcus@gnu.org>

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

#ifndef X86_64_PIC_H
#define X86_64_PIC_H X86_64_PIC_H

#include "arch.h"
#include "idt.h"


/* initialize the programmable interrupt controller */
void pic_init ();


#define PIC_NUM_IRQS 16


/* Register the IRQ handler HANDLER for IRQ number IRQ_NO. */
bool irq_register (int irq_no, void (*handler) (int));

/* Unmask the interrupt IRQ_NO.  */
void irq_unmask (int irq_no);

/* Acknowledge the interrupt IRQ_NO.  */
void irq_ack (int irq_no);


/* called by the idt handler to ask the pic to handle an interrupt */
void pic_handle_irq (struct interrupt_context *context);

#endif
