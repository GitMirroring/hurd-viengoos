/* thread.h - Architecture specific thread.
   Copyright (C) 2007 Tom Bachmann  <e_mc_h2@web.de>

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

#ifndef X86_64_THREAD_H
#define X86_64_THREAD_H X86_64_THREAD_H
#include "arch.h"

/* The machine state we save at every kernel enter, even if no thread
   switch happens.  */
typedef struct __attribute__((__packed__))
               __attribute__((__aligned__(16))) /* minimum stack alignment */
{
  /* XXX the order of these is _hardwired_ in the interrupt/syscall
         handlers */
  uintptr_t ret_addr; /* the exit path pointer. */

  uintptr_t rbx;
  uintptr_t rcx;
  uintptr_t rdx;
  uintptr_t rbp;
  uintptr_t rsi;
  uintptr_t rdi;
  uintptr_t r8;
  uintptr_t r9;
  uintptr_t r10;
  uintptr_t r11;
  uintptr_t r12;
  uintptr_t r13;
  uintptr_t r14;
  uintptr_t r15;

  uintptr_t __pad; /* we need to pad to have size%16==0 */
#define X86_64_CTX_PAD 1
  uintptr_t rax;

  /* num and/or err might be dummies and are only ever valid if the kernel
     was entered due to an interrupt */
  uintptr_t num;
  uintptr_t err;
  uintptr_t rip;
  uintptr_t cs;
  uintptr_t rfl;
  uintptr_t rsp;
  uintptr_t ss;
} x86_64_context_t;

#endif
