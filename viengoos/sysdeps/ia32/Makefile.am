noinst_LIBRARIES = libkernel-arch.a

libkernel_arch_a_CPPFLAGS = $(KERNEL_CPPFLAGS) \
                               -I$(srcdir) -I$(top_srcdir)/viengoos
libkernel_arch_a_CFLAGS = $(KERNEL_CFLAGS)
libkernel_arch_a_SOURCES = ia32-output.c ia32-crt0.S ia32-cmain.c
