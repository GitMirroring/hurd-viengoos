#include <assert.h>
#include "thread.h"
#include "scheduler.h"
#include "gdt.h"
#include "x86-64.h"
#include "debug.h"
#include "activity.h"

#define S_(x) #x
#define S(x) S_(x)
#define CONCAT(a, b) a##b

#ifndef NDEBUG
static void
breakpoint (int argc, char *argv[])
{
  struct thread *thread = current_thread;

  if (argc < 2)
    {
      printf ("Usage: breakpoint [thread] addr [register]\n"
	      "Usage: breakpoint [thread] --list\n"
	      "(Setting a breakpoint to zero disables it.)\n");
      return;
    }

  int addr_index = 1;
  if (argc > 2)
    {
      vg_oid_t oid = strtol (argv[1], NULL, 16);
      struct vg_object *object
	= object_find (root_activity, oid, -1, VG_OBJECT_POLICY_VOID);
      if (! object)
	{
	  printf ("No such object: "VG_OID_FMT"\n", oid);
	  return;
	}

      if (object_type (object) != vg_cap_thread)
	{
	  printf (VG_OID_FMT" is a %s, not a thread\n",
		  oid, vg_cap_type_string (object_type (object)));
	  return;
	}

      thread = (struct thread *) object;

      addr_index = 2;
    }


  if (! thread)
    {
      printf ("No thread specified\n");
      return;
    }

  if (strcmp (argv[addr_index], "--list") == 0)
    {
      int i;
      for (i = 0; i < 4; i ++)
	printf ("%d: %"PRIxPTR"\n", i, thread->breakpoints[i]);
      return;
    }

  uintptr_t addr = strtoul (argv[addr_index], NULL, 16);

  int reg = -1;
  if (argc > addr_index + 1)
    {
      reg = strtol (argv[addr_index + 1], NULL, 0);
      if (reg < 0 || reg >= 4)
	{
	  printf ("Reg must be between 0 and 3.\n");
	  return;
	}
    }
    
  thread->debugging_enabled = true;

  if (reg == -1)
    for (reg = 0; reg < 4; reg ++)
      if (! thread->breakpoints[reg])
	break;

  if (reg == 4)
    {
      printf ("No free hardware breakpoints available\n");
      return;
    }

  printf ("Setting thread "OBJECT_NAME_FMT "'s breakpoint register #%d "
	  "to %"PRIxPTR"\n",
	  OBJECT_NAME_PRINTF ((struct vg_object *) thread), reg, addr);

  thread->breakpoints[reg] = addr;

  /* Enable branch tracking.  */
  x86_64_wrmsr (0x1d9, 1 /* last branch record.  */);
}

static struct debug_command breakpoint_command = 
  {
    "breakpoint",
    'b',
    "Set a hardware breakpoint at an address for a thread ([thread] addr).",
    (void (*) (int, char *[])) breakpoint,
  };
#endif

void
thread_arch_bootstrap (void)
{
#ifndef NDEBUG
  debug_register (&breakpoint_command);
#endif
}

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
#ifndef NDEBUG
  extern int in_interrupt_handler;
  assertx (in_interrupt_handler == 0, "%d", in_interrupt_handler);
#endif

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

  vm_as_install (current_thread);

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

#ifndef NDEBUG
  if (current_thread->debugging_enabled)
    {
      struct dr7
      {
	union
	{
	  struct
	  {
	    uint64_t l0: 1;
	    uint64_t g0: 1;
	    uint64_t l1: 1;
	    uint64_t g1: 1;
	    uint64_t l2: 1;
	    uint64_t g2: 1;
	    uint64_t l3: 1;
	    uint64_t g3: 1;

	    uint64_t le: 1;
	    uint64_t ge: 1;

	    uint64_t rao: 1;
	    uint64_t raz1: 2;
	
	
	    uint64_t general_detect: 1;

	    uint64_t raz2: 2;

	    uint64_t rw0 : 2;
	    uint64_t len0 : 2;
	    uint64_t rw1 : 2;
	    uint64_t len1 : 2;
	    uint64_t rw2 : 2;
	    uint64_t len2 : 2;
	    uint64_t rw3 : 2;
	    uint64_t len3 : 2;

	    uint64_t mbz : 32;
	  };
	  uint64_t raw;
	};
      };
      build_assert (sizeof (struct dr7) == sizeof (uint64_t));

      struct dr7 dr7 = { { .raw = 0 } };

#define C(n)							\
      if (current_thread->breakpoints[n])			\
	{							\
	  dr7.CONCAT(g, n) = 1;					\
	  dr7.CONCAT(len, n) = 0;				\
	  dr7.CONCAT(rw, n) = 0;				\
	  asm ("mov %0, %%dr"S(n)				\
	       : : "r"(current_thread->breakpoints[n]));	\
	}

      C(0);
      C(1);
      C(2);
      C(3);

      if (dr7.raw)
	{
	  asm ("mov %0, %%dr7" : : "r" (dr7.raw));

	  uintptr_t dr0, dr1, dr2, dr3, dr7;
	  asm ("mov %%dr0, %[dr0]\n\t"
	       "mov %%dr1, %[dr1]\n\t"
	       "mov %%dr2, %[dr2]\n\t"
	       "mov %%dr3, %[dr3]\n\t"
	       "mov %%dr7, %[dr7]\n\t"
	       : [dr0] "=r" (dr0), [dr1] "=r" (dr1),
		 [dr2] "=r" (dr2), [dr3] "=r" (dr3),
		 [dr7] "=r" (dr7));
	}
      else
	current_thread->debugging_enabled = false;
    }

  if (! current_thread->debugging_enabled)
    {
      uintptr_t disable = 0;
      asm ("mov %0, %%dr7" : : "r" (disable));
    }
#endif

  if (current_thread->regs_restore_all)
    {
      debug (5, "Return using iret");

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
		    "pushq ("S(RSP)"*8)(%%rdi)\n\t"
		    "pushq ("S(RFLAGS)"*8)(%%rdi)\n\t"
		    "pushq $"S(SEGSEL_CODE_USER)"\n\t"
		    "pushq ("S(RIP)"*8)(%%rdi)\n\t"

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
      debug (5, "Return using sysret");

      asm volatile ("mov %[rflags], %%r11\n\t"
		    /* We don't want to take an interrupt while on the
		       user's stack.  If we take an interrupt after
		       restoring the user's sp but before executing
		       sysretq, the interrupt handler won't switch
		       back to the kernel stack.  Damn!  */
		    "cli\n\t"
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
