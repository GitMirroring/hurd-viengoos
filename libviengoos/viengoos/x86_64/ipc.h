/* bits/ipc.h - Interprocess communication mechanism for x86-64.
   Copyright (C) 2009 Free Software Foundation, Inc.
   Written by Neal H. Walfield <neal@gnu.org>.

   This file is part of the GNU Hurd.

   GNU Hurd is free software: you can redistribute it and/or modify it
   under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   GNU Hurd is distributed in the hope that it will be useful, but
   WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with GNU Hurd.  If not, see
   <http://www.gnu.org/licenses/>.  */

#ifndef _VIENGOOS_BITS_IPC_H
#define _VIENGOOS_BITS_IPC_H 1

static inline error_t
vg_ipc_syscall (uintptr_t flags,
		vg_addr_t recv_activity, vg_addr_t recv_messenger,
		vg_addr_t recv_buf, vg_addr_t recv_inline_cap,
		vg_addr_t send_activity, vg_addr_t target_messenger,
		vg_addr_t send_messenger, vg_addr_t send_buf,
		uintptr_t send_inline_word1, uintptr_t send_inline_word2,
		vg_addr_t send_inline_cap)
{
  error_t err = 0;

  int dummy;
#ifndef NDEBUG
  uint64_t ret = __builtin_return_address (0);
#endif
  __asm__ __volatile__
    ("movq %[recv_inline_cap], %%r8\n\t"
     "movq %[send_activity], %%r9\n\t"
     "movq %[send_messenger], %%r10\n\t"
     "movq %[send_buf], %%r12\n\t"
     "movq %[send_inline_word1], %%r13\n\t"
     "movq %[send_inline_word2], %%r14\n\t"
     "movq %[send_inline_cap], %%r15\n\t"
     "movq %[target_messenger], %%rax\n\t"
     "pushq %%rbp\n\t"
     "mov %%rcx, %%rbp\n\t"
     "syscall\n\t"
     "popq %%rbp\n\t"
     : "=a" (err), "=D"(dummy), "=S"(dummy), "=d"(dummy), "=b"(dummy),
       "=c"(dummy)
     : "D" (flags),
       "S" (recv_activity),
       "d" (recv_messenger),
       "b" (recv_buf),
#ifndef NDEBUG
       "c" (ret),
#endif
       [recv_inline_cap] "m" (recv_inline_cap),
       [send_activity] "m" (send_activity),
       [target_messenger] "m" (target_messenger),
       [send_messenger] "m" (send_messenger),
       [send_buf] "m" (send_buf),
       [send_inline_word1] "m" (send_inline_word1),
       [send_inline_word2] "m" (send_inline_word2),
       [send_inline_cap] "m" (send_inline_cap)
     : "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15",
       "memory");

  return err;
}
#endif
