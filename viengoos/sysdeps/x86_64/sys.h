/* sys.h - System definitions for x86-64.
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

#ifndef X86_64_SYS_H
#define X86_64_SYS_H 1

#ifndef ASM
# include "x86-64.h"
# include <assert.h>
#endif

/* When compiling with -mcmodel=kernel, the kernel must run in the top
   2 GB of the virtual address space.  We map this area idempotently
   to the first 2GB of physical memory.  */
#define KERNEL_OFFSET UINT64_C (0xffffffff80000000)

/* Given the above, we map the next 62 GB of physical RAM to the first
   62GB of the top 64GB of the virtual address space.  */
#define PHYS_MEM_OFFSET UINT64_C (0xfffffff000000000)
#ifndef ASM
build_assert (PHYS_MEM_OFFSET == -(UINT64_C(1) << 36));
#endif

/* Kernel stack size.  */
#define STACK_SIZE (16 * 4096)

#define kv_to_phys(v)							\
  ({									\
    /* V should be a pointer.  */					\
    void *v__ = (v);							\
    uint64_t v_ = (uint64_t) v__;					\
									\
    extern uintptr_t first_frame, last_frame;				\
    if (first_frame && last_frame)					\
      {									\
	assertx (first_frame <= (v_),					\
		 "%"PRIxPTR" <= %"PRIxPTR" <= %"PRIxPTR,		\
		 first_frame, (v_), last_frame);			\
	assertx (v_ <= last_frame,					\
		 "%"PRIxPTR" <= %"PRIxPTR" <= %"PRIxPTR,		\
		 first_frame, (v_), last_frame);			\
      }									\
									\
    ((v_ - PHYS_MEM_OFFSET) + UINT64_C (2) * 1024 * 1024 * 1024)	\
      & (UINT64_C (64) * 1024 * 1024 * 1024 - 1);			\
  })
#define phys_to_kv(p)							\
  ({									\
    uint64_t p_ = (p);							\
    uint64_t v = (((p_) + (UINT64_C (62) * 1024 * 1024 * 1024))		\
		  & (UINT64_C (64) * 1024 * 1024 * 1024 - 1))		\
      + PHYS_MEM_OFFSET;						\
									\
    extern uintptr_t first_frame, last_frame;				\
    if (first_frame && last_frame)					\
      {									\
	assertx (first_frame <= (v),					\
		 "%"PRIxPTR" <= (%"PRIxPTR" =>) %"PRIxPTR" <= %"PRIxPTR, \
		 first_frame, p_, v, last_frame);			\
	assertx (v <= last_frame,					\
		 "%"PRIxPTR" <= (%"PRIxPTR" =>) %"PRIxPTR" <= %"PRIxPTR, \
		 first_frame, p_, v, last_frame);			\
      }									\
									\
    (void *) v;								\
  })


#define RSP 0
#define RIP 1
#define RFLAGS 2
#define RDI 3
#define RAX 4
#define RBX 5
#define RCX 6
#define RDX 7
#define RBP 8
#define RSI 9
#define R8 10
#define R9 11
#define R10 12
#define R11 13
#define R12 14
#define R13 15
#define R14 16
#define R15 17
#define RGS 18
#define REGS_COUNT 19

#define REGS_FMT							\
  "\n  rsp: %016lx   gs: %016lx\n"					\
  "  rip: %016lx  rfl: %016lx ("RFLAGS_FMT")\n"				\
  "  rax: %016lx  rbx: %016lx  rcx: %016lx\n"				\
  "  rdx: %016lx  rsi: %016lx  rdi: %016lx\n"				\
  "  rbp: %016lx   r8: %016lx   r9: %016lx\n"				\
  "  r10: %016lx  r11: %016lx  r12: %016lx\n"				\
  "  r13: %016lx  r14: %016lx  r15: %016lx\n"				\
  "  pml4: %016lx\n"							\
  "  Breakpoints %s: dr0: %016lx  dr1: %016lx\n"			\
  "  dr2: %016lx  dr3: %016lx"
#define REGS_PRINTF(t)					\
  (t)->regs[RSP],					\
  (t)->regs[RGS],					\
  (t)->regs[RIP],					\
  (t)->regs[RFLAGS],					\
  RFLAGS_PRINTF (rflags ((t)->regs[RFLAGS])),		\
  (t)->regs[RAX],					\
  (t)->regs[RBX],					\
  (t)->regs[RCX],					\
  (t)->regs[RDX],					\
  (t)->regs[RSI],					\
  (t)->regs[RDI],					\
  (t)->regs[RBP],					\
  (t)->regs[R8],					\
  (t)->regs[R9],					\
  (t)->regs[R10],					\
  (t)->regs[R11],					\
  (t)->regs[R12],					\
  (t)->regs[R13],					\
  (t)->regs[R14],					\
  (t)->regs[R15],					\
  (unsigned long) (t)->pml4,				\
  (t)->debugging_enabled ? "enabled" : "disabled",	\
  (t)->breakpoints[0],					\
  (t)->breakpoints[1],					\
  (t)->breakpoints[2],					\
  (t)->breakpoints[3]

#define THREAD_SYSDEP_MEMBERS					      \
  /* The root of the address space.  */				      \
  struct page_table *pml4;					      \
  /* A thread's register file.  */				      \
  uintptr_t regs[REGS_COUNT];					      \
  /* Whether to restore all registers or just %rsp, %rip, %rflags and \
     %rax.  */							      \
  uintptr_t regs_restore_all;					      \
								      \
  /* Debugging state.  */					      \
  /* If false, then no debugging facilities are assumed to be in use.  */ \
  bool debugging_enabled;					      \
  /* x86-64 has 4 hardware breakpoints.  */			      \
  uintptr_t breakpoints[4];					      \
  /* Whether to single step.  */				      \
  bool single_step;

#define thread_sp(thread) ((thread)->regs[RSP])
#define thread_sp_set(thread, sp)		\
  do {						\
    uintptr_t sp_ = (sp);			\
    (thread)->regs[RSP] = sp_;			\
  } while (0)

#define thread_ip(thread) ((thread)->regs[RIP])
#define thread_ip_set(thread, ip)		\
  do {						\
    uintptr_t ip_ = (ip);			\
    (thread)->regs[RIP] = ip_;			\
  } while (0)

#define RFLAGS_USER_SETTABLE			\
  ({						\
    struct rflags rflags;			\
    rflags.raw = 0;				\
    rflags.cf = 1;				\
    rflags.pf = 1;				\
    rflags.af = 1;				\
    rflags.zf = 1;				\
    rflags.sf = 1;				\
    rflags.df = 1;				\
    rflags.of = 1;				\
    rflags.ac = 1;				\
    rflags.raw;					\
   })

#define thread_flags(thread) ((thread)->regs[RFLAGS])
#define thread_flags_set(thread, rflags)			\
  do {								\
    uintptr_t rflags_ = (rflags);				\
    (thread)->regs[RFLAGS] = (rflags_ & RFLAGS_USER_SETTABLE);	\
  } while (0)

#define thread_user_handle(thread) ((thread)->regs[RGS])
#define thread_user_handle_set(thread, gs)	\
  do {						\
    uintptr_t gs_ = (gs);			\
    (thread)->regs[RGS] = gs_;			\
  } while (0)

#define thread_return_set(thread, ret_code)	\
  do {						\
    uintptr_t ret_code_ = (ret_code);		\
    (thread)->regs[RAX] = ret_code_;		\
  } while (0)

#define MAPPING_SYSDEP_MEMBERS			\
  /* The pte this mapping corresponds to.  */	\
  struct pte *pte;

#endif
