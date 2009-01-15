/* idt.c - idt code for x86_64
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

#include <assert.h>

#include "idt.h"
#include "gdt.h"
#include "pic.h"
#include "tss.h"
#include "util.h"
#include "kernel-offset.h"

/* The x86_64 abi demands a so-called "red zone", a 128b area area
   below the rsp that must not be disturbed by interrupt or signal
   handlers. This must be disable passing -mno-red-zone, as the hardware
   will always overwrite that area on interrupt.
   (We could use the ist to switch the stack unconditionally on interrupt
    and switch to a new stack before enabling interrupts, but that seems
    to be overly complicated.) */


/* interrupt gate descriptor (mostly equivalent to sysdesc_t) */
typedef struct __attribute__((__packed__))
{
  uintptr_t offset_l : 16;
  uintptr_t selector : 16;
  uintptr_t ist      : 3;
  uintptr_t rsv_ing1 : 5;
  uintptr_t type     : 4;
  uintptr_t mbz      : 1;
  uintptr_t dpl      : 2;
  uintptr_t p        : 1;
  uintptr_t offset_h : 48;
  uintptr_t rsv_ign2 : 32;
} igd_t; /* interrupt_gate_descriptor_t or
            int_gate_desc_t are unspellable */


static void
igd_init (igd_t* s, uintptr_t a, unsigned ist)
{
  s -> offset_l = a & ((1 << 16) - 1);
  s -> selector = SEGSEL_CODE_SYS;
  s -> ist      = ist;
  s -> type     = X86_64_SYSDESC_TYPE_INT_GATE; // XXX ?
  s -> mbz      = 0;
  s -> dpl      = 0; // XXX ?
  s -> p        = 1;
  s -> offset_h = a >> 16;
}


igd_t idt[NUM_INTERRUPT_VECTORS];


/* macros that generate lowleve stubs for interrupt handlers */
#define HANDLER_IMPL(n) \
  asm (".text\n" \
       "handler" #n ":\n" \
       "  pushq $" #n "\n" \
       "  jmp handler_common\n"); \
  void handler##n ();

#define HANDLER_IMPL_NOERR(n) \
  asm (".text\n" \
       "handler" #n ":\n" \
       "  pushq $0\n" \
       "  pushq $" #n "\n" \
       "  jmp handler_common\n"); \
  void handler##n ();


/* create all necessary lowlevel stubs */
#define I HANDLER_IMPL
#define IN HANDLER_IMPL_NOERR

/* interrupts */
IN(0) IN(1) IN(2) IN(3) IN(4) IN(5) IN(6) IN(7) I(8) IN(9) /* reserved */
I(10) I(11) I(12) I(13) I(14) IN(15) /* reserved */ IN(16) IN(17)
IN(18) IN(19) I(30) /* XXX 30? */

/* reserved */
I(20) I(21) I(22) I(23) I(24) I(25) I(26) I(27) I(28) I(29) I(31)

/* irqs */
IN(32) IN(33) IN(34) IN(35) IN(36) IN(37) IN(38) IN(39) IN(40) IN(41)
IN(42) IN(43) IN(44) IN(45) IN(46) IN(47)

/* magic number passed by not implemented interrupts */
#define NOTIMP_MAGIC 1202458324


/* handler for unimplemented interrupts and code common to all handler
   stubs */
asm (".text\n"
     "handler_notimp:\n"
     "  pushq $" STRINGIFY (NOTIMP_MAGIC) "\n"
     "  jmp handler_common\n"
     ""
     "handler_common:\n"
     "  pushq %rax\n"
#if X86_64_CTX_PAD
     "  pushq $0\n"
#endif
     "  pushq %r15\n"
     "  pushq %r14\n"
     "  pushq %r13\n"
     "  pushq %r12\n"
     "  pushq %r11\n"
     "  pushq %r10\n"
     "  pushq %r9\n"
     "  pushq %r8\n"
     "  pushq %rdi\n"
     "  pushq %rsi\n"
     "  pushq %rbp\n"
     "  pushq %rdx\n"
     "  pushq %rcx\n"
     "  pushq %rbx\n"
     "  leaq arch_return_from_interrupt, %rax\n"
     "  pushq %rax\n"
     ""
     "  movq %rsp, %rdi\n"       /* pass the current context in rdi */
     /* Don't switch stack if fault in kernel. This also supports the idle
        function. */
     /* XXX this assumes that we only ever have
            current_thread == THREAD_INVAL while cpl == 0
        XXX Good idea? Should we support diagnosable kernel faults at all?
            Probably not unconditionally if we handle idle differently.
        XXX The offset is HARDWIRED. In future, we will want to use an
            asm-offsets.h-like mechanism instead */
     "  cmpq $("STRINGIFY(KERNEL_OFFSET_ASM)"), (19*8)(%rsp)\n"
     "  jae from_kernel\n"
     "  leaq stack + "STRINGIFY (STACK_SIZE)", %rsp\n"
     "from_kernel:\n"
     ""
     "  call handler\n"
     "  movq %rax, %rsp\n"
     "  ret\n"
     ""
     ".global arch_return_from_interrupt\n" /* needed by arch_setup_root */
     "arch_return_from_interrupt:\n"
     ""
     "  popq %rbx\n"
     "  popq %rcx\n"
     "  popq %rdx\n"
     "  popq %rbp\n"
     "  popq %rsi\n"
     "  popq %rdi\n"
     "  popq %r8\n"
     "  popq %r9\n"
     "  popq %r10\n"
     "  popq %r11\n"
     "  popq %r12\n"
     "  popq %r13\n"
     "  popq %r14\n"
     "  popq %r15\n"
#if X86_64_CTX_PAD
     "  popq %rax\n"
#endif
     "  popq %rax\n"
     "  addq $16, %rsp\n" /* skip error code and interrupt number */
     "  iretq\n"
     );
void handler_notimp ();


/* human readable interrupt names */
const char* interrupt_names[] =
{
  "divide-by-zero",
  "debug",
  "non-maskable-interrupt",
  "breakpoint",
  "overflow",
  "bound-range",
  "invalid-opcode",
  "device-not-available",
  "double-fault",
  "coprocessor-segment-overrun (reserved)",
  "invalid-tss",
  "segment-not-present",
  "stack",
  "general-protection",
  "page-fault",
  "reserved",
  "x87 floating-point exception-pending",
  "alignment-check",
  "machine-check",
  "simd floating-point",
  "reserved",
  "reserved",
  "reserved",
  "reserved",
  "reserved",
  "reserved",
  "reserved",
  "reserved",
  "reserved",
  "reserved",
  "security exception",
  "reserved",
};

static const char*
get_int_name (unsigned num)
{
  if (num >= sizeof (interrupt_names) / sizeof (interrupt_names[0]))
    return "<unknown>";
  return interrupt_names[num];
}


/* the highlevel interrupt handler
   returns the current threads context */
trapframe_t*
handler (trapframe_t* t)
{
  /* XXX currently we root all interrupts into this handler,
         just to demangle manually, to mangle them again calling
         pic_handle_irq, and to demangle them there again */

  if (t -> num == NOTIMP_MAGIC)
    panic ("Not implemented/expected interrupt!");

  if (t -> num >= IRQ_BASE)
    {
      pic_handle_irq (t);
      return t;
#if 0
      sched_return ();

      /* support the idle function */
      if (current_thread != THREAD_INVAL)
        return & current_thread -> arch.ctx;
      else
        return t;
#endif
    }

  uintptr_t cr2;
  asm ("movq %%cr2, %0" : "=r" (cr2));

  panic ("Interrupt #%u (%s)!\n"
         "  err: 0x%lx\n"
         "  rip: 0x%lx\n"
         "  cs:  0x%lx\n"
         "  rfl: 0x%lx\n"
         "  rsp: 0x%lx\n"
         "  ss:  0x%lx\n"
         "  cr2: %p\n"
         "  other registers:\n"
         "   rax: 0x%016lx   rbx: 0x%016lx   rcx: 0x%016lx\n"
         "   rdx: 0x%016lx   rbp: 0x%016lx   rsi: 0x%016lx\n"
         "   rdi: 0x%016lx    r8: 0x%016lx    r9: 0x%016lx\n"
         "   r10: 0x%016lx   r11: 0x%016lx   r12: 0x%016lx\n"
         "   r13: 0x%016lx   r14: 0x%016lx   r15: 0x%016lx\n",
         t -> num,
         get_int_name (t -> num),
         t -> err, t -> rip, t -> cs, t -> rfl, t -> rsp, t -> ss, cr2,
         t -> rax, t -> rbx, t -> rcx, t -> rdx, t -> rbp, t -> rsi,
         t -> rdi, t -> r8, t -> r9, t -> r10, t -> r11, t -> r12,
         t -> r13, t -> r14, t -> r15);
}


/* initialize the interrupt descriptor table */
void
idt_init ()
{
#define REGISTER(n) \
    igd_init (&idt[n], (uintptr_t) handler##n, 0);
#define R REGISTER
  R (0) R (1) R (2) R (3) R (4) R (4) R (5) R (6) R (7) R (8) R (9) R (10)
  R (11) R (12) R (13) R (14) R (15) R (16) R (17) R (18) R (19) R (20)
  R (21) R (22) R (23) R (24) R (25) R (26) R (27) R (28) R (29) R (30)
  R (31) R (32) R (33) R (34) R (35) R (36) R (37) R (38) R (39) R (40)
  R (41) R (42) R (43) R (44) R (45) R (46) R (47)

  /* initialize all other vectors to the "not implemented" handler */
#define NUM_SPECIAL 48 /* XXX move somewhere better? */
  for (unsigned i = NUM_SPECIAL;i < NUM_INTERRUPT_VECTORS;++i)
    igd_init (&idt[i], (uintptr_t) handler_notimp, 0);

  /* load the idt address */
  x86_64_pseudosel_t p = {sizeof (idt), (uintptr_t) &idt};
  asm volatile ("lidt %0" :: "m" (p));

  /* make sure #nm is triggered */
  x86_64_load_cr0 (X86_64_CR0_EM, false);
  x86_64_load_cr0 (X86_64_CR0_MP, true);
}
