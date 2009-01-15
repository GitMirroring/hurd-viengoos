noinst_LIBRARIES = libkernel-arch.a

libkernel_arch_a_CPPFLAGS = $(KERNEL_CPPFLAGS) \
                            -I$(srcdir) -I$(top_srcdir)/viengoos
libkernel_arch_a_CFLAGS = $(KERNEL_CFLAGS)
libkernel_arch_a_SOURCES = x86_64-output.c boot.S boot32.c boot64.c \
			   shutdown.c gdt.c tss.c idt.c pic.c timer.c

# This is highly discouraged, but the usual hack-around does not work as we
# have not only an additional flag but also must convert the object.
# This conversion basically means that we pretend the object contains 64 bit
# code to link it with the rest of the kernel and that we rename all
# sections to begin with .low. so that they are linked at a low address.
libkernel_arch_a-boot32.o: boot32.c
	$(COMPILE) -std=gnu99 -m32 -c -o $@ $<
	$(OBJCOPY) -O elf64-x86-64 --prefix-sections .low $@ $@
