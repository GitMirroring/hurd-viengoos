#include <assert.h>
#include "thread.h"
#include "scheduler.h"
#include "gdt.h"
#include "x86-64.h"

void
thread_arch_init (struct thread *thread)
{
  struct rflags rflags;
  rflags.raw = 0;
  rflags.if_ = 1;

  thread->regs[RFLAGS] = rflags.raw;

  debug (5, DEBUG_BOLD (RFLAGS_FMT " (%lx)"),
	 RFLAGS_PRINTF (rflags (thread->regs[RFLAGS])),
	 thread->regs[RFLAGS]);

  return;
}

void
thread_arch_deinit (struct thread *thread)
{
  return;
}

void
thread_resume (void)
{
  if (! current_thread)
    panic ("Aiiie!  Nothing to run...");

  debug (5, "Resuming thread (%p) "OBJECT_NAME_FMT":\n" REGS_FMT,
	 current_thread,
	 OBJECT_NAME_PRINTF ((struct vg_object *) current_thread),
	 REGS_PRINTF (current_thread));

#ifndef NDEBUG
  /* Assert that interrupts are enabled.  */
  {
    struct rflags rflags;
    rflags.raw = 0;
    asm ("pushfq\n\t"
	 "popq %0" : "=r" (rflags));
    assertx (rflags.if_,
	     RFLAGS_FMT " (%lx)",
	     RFLAGS_PRINTF (rflags), rflags.raw);
  }
#endif


#ifndef NDEBUG
  if (current_thread->pml4)
    {
      uintptr_t cr3;
      asm ("movq %%cr3, %0" : "=r" (cr3));
      uintptr_t pml4 = kv_to_phys (current_thread->pml4);
      assertx (pml4 == cr3,
	       "%"PRIxPTR" != %"PRIxPTR,
	       pml4, cr3);
    }
#endif

  assertx (rflags (current_thread->regs[RFLAGS]).if_,
	   RFLAGS_FMT " (%lx)",
	   RFLAGS_PRINTF (rflags (current_thread->regs[RFLAGS])),
	   current_thread->regs[RFLAGS]);

  asm volatile ("mov %[gs], %%rbx\n\t"
		"mov %%rbx, %%gs \n\t"
		"wrmsr\n\t"
		:: "a" (current_thread->regs[RGS]),
		 "d" (current_thread->regs[RGS] >> 32),
		 "c"(X86_64_MSR_GSBASE),
		 [gs] "i" (SEGSEL_GS)
		: "rbx");

  if (current_thread->regs_restore_all)
    {
#define S_(x) #x
#define S(x) S_(x)
      asm volatile (/* Set up a interrupt context frame:

                         SS       <- high
			 RSP
			 RFLAGS
			 CS
			 RIP      <- low

		       All fields are padded to 8 bytes.

		       As we are returning to 64-bit long mode, We can
		       just use invalid segments for the SS and CS.  */
		    /* SS.  */
		    "pushq $"S(SEGSEL_STACK_USER)"\n\t"
		    /* RIP.  */
		    "mov ("S(RSP)"*8)(%%rdi), %%rbx\n\t"
		    "pushq %%rbx\n\t"
		    "mov ("S(RFLAGS)"*8)(%%rdi), %%rbx\n\t"
		    "pushq %%rbx\n\t"
		    "pushq $"S(SEGSEL_CODE_USER)"\n\t"
		    "mov ("S(RIP)"*8)(%%rdi), %%rbx\n\t"
		    "pushq %%rbx\n\t"

		    /* Restore the rest of the registers.  */
		    "mov ("S(RAX)"*8)(%%rdi), %%rax\n\t"
		    "mov ("S(RBX)"*8)(%%rdi), %%rbx\n\t"
		    "mov ("S(RCX)"*8)(%%rdi), %%rcx\n\t"
		    "mov ("S(RDX)"*8)(%%rdi), %%rdx\n\t"
		    "mov ("S(RBP)"*8)(%%rdi), %%rbp\n\t"
		    "mov ("S(RSI)"*8)(%%rdi), %%rsi\n\t"
		    "mov ("S(R8)"*8)(%%rdi), %%r8\n\t"
		    "mov ("S(R9)"*8)(%%rdi), %%r9\n\t"
		    "mov ("S(R10)"*8)(%%rdi), %%r10\n\t"
		    "mov ("S(R11)"*8)(%%rdi), %%r11\n\t"
		    "mov ("S(R12)"*8)(%%rdi), %%r12\n\t"
		    "mov ("S(R13)"*8)(%%rdi), %%r13\n\t"
		    "mov ("S(R14)"*8)(%%rdi), %%r14\n\t"
		    "mov ("S(R15)"*8)(%%rdi), %%r15\n\t"
		    "mov ("S(RDI)"*8)(%%rdi), %%rdi\n\t"

		    /* And return.  */
		    "iretq\n\t"
		    :
		    : "D" (&current_thread->regs[0]));
      panic ("iret failed!");
    }
  else
    {
      asm volatile ("mov %[rflags], %%r11\n\t"
		    "mov %[rsp], %%rsp\n\t"
		    "sysretq\n\t"
		    :
		    : [rflags] "m" (current_thread->regs[RFLAGS]),
		      [rsp] "m" (current_thread->regs[RSP]),
		      "a" (current_thread->regs[RAX]),
		      "c" (current_thread->regs[RIP]));
      panic ("sysret failed!");
    }
}
