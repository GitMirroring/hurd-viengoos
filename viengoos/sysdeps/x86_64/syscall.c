/* syscall.h - Syscall entry and exit handling.
   Copyright (C) 2009 Free Software Foundation, Inc.
   Written by Neal H. Walfield <neal@gnu.org>.

   This file is part of the GNU Hurd.

   The GNU Hurd is free software; you can redistribute it and/or
   modify it under the terms of the GNU General Public License as
   published by the Free Software Foundation; either version 3 of the
   License, or (at your option) any later version.

   The GNU Hurd is distributed in the hope that it will be useful, but
   WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see
   <http://www.gnu.org/licenses/>.  */

#include "sys.h"
#include "server.h"
#include "scheduler.h"
#include "thread.h"
#include "bottom-half.h"

void __attribute__ ((used))
return_to_user_land (void)
{
  for (;;)
    {
      bottom_half_run ();

      schedule (NULL);
      if (likely (current_thread))
	break;

      asm ("hlt");
    }
  thread_resume ();

  panic ("Failed to schedule something!!!");
}

#ifndef NDEBUG
uintptr_t user_ret;
#endif

static void __attribute__ ((used))
dummy (void)
{
#define S_(x) #x
#define S(x) S_(x)
  /* On entry, RCX contains the user's RIP and R11 the user's flags.  */
  asm volatile
    (".global syscall_entry\n\t"
     "syscall_entry:\n\t"

#ifndef NDEBUG
     "mov %%rbp, user_ret\n\t"
#endif

     /* Save the user's RSP in RBP and switch to the kernel stack.  */
     "mov %%rsp, %%rbp\n\t"
     "leaq stack_end, %%rsp\n\t"

     /* Now that we are running on the kernel stack, we can reenable
	interrupts.  */
     "sti\n\t"

     /* Save the user's RSP on the stack.  */
     "pushq %%rbp\n\t"

     /* Set RBP to point to the current thread's register file.  */
     "movq current_thread, %%rbp\n\t"
     "addq %[save_area_offset], %%rbp\n\t"
     
     /* Note that we do not need to save all of the registers on
	return.  (This relies on the fact that
	thread->regs_restore_all is the first word after the register
	save area.)  */
     "movq $0, "S(REGS_COUNT)"*8(%%rbp)\n\t"

     /* Save the caller's RIP (in rcx), RSP (top of stack), RFLAGS (in
	r11).  Set the saved RAX to zero as per the Viengoos ABI.  */
     "mov %%rcx, "S(RIP)"*8(%%rbp)\n\t"
     "popq "S(RSP)"*8(%%rbp)\n\t"
     "mov %%r11, "S(RFLAGS)"*8(%%rbp)\n\t"
     "movq $0, "S(RAX)"*8(%%rbp)\n\t"

     /* Call the C system call handler.  */

     /* 5 of the first 6 arguments already "happen" to be in the right
	place.  */
     /* rdi: flags.  */
     /* rsi: recv_activity.  */
     /* rdx: recv_messenger.  */
     /* rbx -> rcx: recv_buf.  */
     "mov %%rbx, %%rcx\n\t"
     /* r8: recv_inline_cap.  */
     /* r9: send_activity.  */ 

     /* Push the remaining arguments on the stack (in reserve order!).  */
     /* r15: inline_cap.  */
     "pushq %%r15\n\t"
     /* r14: inline_word2.  */
     "pushq %%r14\n\t"
     /* r13: inline_word1.  */
     "pushq %%r13\n\t"
     /* r12: send_buf.  */
     "pushq %%r12\n\t"
     /* r10: send_messenger.  */
     "pushq %%r10\n\t"
     /* rax: target_messenger.  */
     "pushq %%rax\n\t"

     /* Zero the frame pointer and push a return address of 0.  */
     "xor %%rbp, %%rbp\n\t"
     "cld\n\t"
     "lea return_to_user_land, %%rax\n\t"
     "pushq %%rax\n\t"
     "jmp dispatcher\n\t"
     :: [save_area_offset]"n"(offsetof (struct thread, regs)));
}
