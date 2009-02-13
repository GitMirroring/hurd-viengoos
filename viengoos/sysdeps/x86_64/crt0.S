#define ASM
#include "sys.h"

	.code64

	.section .stack
	/* our stack */
        .align 16
        .skip STACK_SIZE

	.section .text
	.global _start64
_start64:
	leaq stack_end, %rsp

	/* Reset EFLAGS.  */
	push $0
	popf

	/* Now enter the cmain function.  Instead of using call, we
	jump and put a return address of 0 on the stack.  We also zero
	the frame pointer.  In this way, __builtin_return_address
	works more reliably.  */
	push $0
	xor %rbp, %rbp
	jmp cmain

