/* boot64.c - 64 bit startup code for x86_64.
   Copyright (C) 2007 Tom Bachmann <e_mc_h2@web.de>

   This file is part of the GNU Hurd.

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

#include <alloca.h>
#include <assert.h>
#include <string.h>

#include "arch.h"
#include "output.h"
#include "x86-64.h"
#include "gdt.h"
#include "idt.h"
#include "pic.h"
#include "timer-arch.h"
#include "tss.h"
#include "boot-modules.h"
#include "sys.h"
#include "memory.h"
#include "zalloc.h"

#include "multiboot.h"

/* XXX move to multiboot.h? */
#define MULTIBOOT_INFO_FLAG_MEM              0
#define MULTIBOOT_INFO_FLAG_BOOTDEV          1
#define MULTIBOOT_INFO_FLAG_CMDLINE          2
#define MULTIBOOT_INFO_FLAG_MODS             3
#define MULTIBOOT_INFO_FLAG_SYMTAB_AOUT      4
#define MULTIBOOT_INFO_FLAG_ELF_SHT          5
#define MULTIBOOT_INFO_FLAG_MMAP             6
#define MULTIBOOT_INFO_FLAG_DRIVES           7
#define MULTIBOOT_INFO_FLAG_CONFIG_TAB       8
#define MULTIBOOT_INFO_FLAG_BOOT_LOADER_NAME 9
#define MULTIBOOT_INFO_FLAG_APM_TAB          10
#define MULTIBOOT_INFO_FLAG_GRAPHICS_TAB     11

/* XXX move to common header?
   Check if the bit BIT in FLAGS is set.  */
#define CHECK_FLAG(flags,bit)	((flags) & (1ul << (bit)))


/* The multiboot info. */
static multiboot_info_t* boot_info;

static void
debug_dump (void)
{
  multiboot_info_t *mbi = (multiboot_info_t *) boot_info;

  if (CHECK_FLAG (mbi->flags, 9))
    debug (1, "Booted by %s", (char *) (uintptr_t) mbi->boot_loader_name);

  if (CHECK_FLAG (mbi->flags, 0))
    debug (1, "Memory: Lower %u KB, Upper %u KB",
	   mbi->mem_lower, mbi->mem_upper);

  if (CHECK_FLAG (mbi->flags, 3))
    {
      module_t *mod = (module_t *) (uintptr_t) mbi->mods_addr;
      int nr;

      for (nr = 0; nr < mbi->mods_count; nr++)
	debug (1, "Module %i: Start 0x%x, End 0x%x, Cmd %s",
	       nr + 1, mod[nr].mod_start, mod[nr].mod_end,
	       (char *) (uintptr_t) mod[nr].string);
    }

  if (CHECK_FLAG (mbi->flags, 6))
    {
      memory_map_t *mmap = (memory_map_t *) (uintptr_t) mbi->mmap_addr;
      debug (5, "mmap at %p, %"PRId32" bytes\n", mmap, mbi->mmap_length);

      int nr;
      for (mmap = (memory_map_t *) (uintptr_t) mbi->mmap_addr, nr = 1;
	   (uint64_t) mmap < mbi->mmap_addr + mbi->mmap_length;
	   mmap = (memory_map_t *) ((uint64_t) mmap
				    + mmap->size + sizeof (mmap->size)),
	     nr ++)
	debug (1, "Memory Map %i: Type %i, Base 0x%lx, Length 0x%lx",
	       nr, mmap->type, mmap->base_addr, mmap->length);
    }
}

int main (int argc, char *argv[]);
void
cmain (uint32_t magic, uint32_t addr)
{
  /* make sure we are running in long mode */
  uintptr_t efer = x86_64_rdmsr (X86_64_MSR_EFER);
  assert (efer & X86_64_EFER_LMA);

  boot_info = (multiboot_info_t*) ((uintptr_t)addr);

  /* panic _should_ try to do something useful even though it is not yet
     initialized */

  if (magic != MULTIBOOT_BOOTLOADER_MAGIC)
    panic ("invalid magic number: 0x%x", magic);

  if (!CHECK_FLAG (boot_info -> flags, MULTIBOOT_INFO_FLAG_MEM)
      && !CHECK_FLAG (boot_info -> flags, MULTIBOOT_INFO_FLAG_MMAP))
    panic ("bootloader did not provide a memory map");

  int argc;
  char** argv;

  if (CHECK_FLAG (boot_info->flags, 2))
    {
      /* A command line was passed.  */
      char *cmdline;
      char *str;
      int nr = 0;

      /* We make a copy so that we leave the multiboot structure
	 completely intact for the root task.  */
      cmdline = alloca (strlen ((char *)(uintptr_t)boot_info->cmdline) + 1);
      __builtin_strcpy (cmdline, (char *)(uintptr_t)boot_info->cmdline);

      str = cmdline;
  
      /* First time around we count the number of arguments.  */
      argc = 1;
      while (*str && *str == ' ')
	str++;

      while (*str)
	if (*(str++) == ' ')
	  {
	    while (*str && *str == ' ')
	      str++;
	    if (*str)
	      argc++;
	  }

      /* We are allowed to allocate the command line vector on the
	 stack, as boot data.  */
      argv = alloca (sizeof (char *) * (argc + 1));

      /* Second time around we fill in the argv.  */
      str = cmdline;

      while (*str && *str == ' ')
	str++;
      argv[nr++] = str;

      while (*str)
	{
	  if (*str == ' ')
	    {
	      *(str++) = '\0';
	      while (*str && *str == ' ')
		str++;
	      if (*str)
		argv[nr++] = str;
	    }
	  else
	    str++;
	}
      argv[nr] = 0;
    }
  else
    {
      argc = 1;

      argv = alloca (sizeof (char *) * 2);
      argv[0] = "viengoos";
      argv[1] = 0;
    }

  main (argc, argv);

  /* never reached */
}

void
find_components (void)
{
  multiboot_info_t *mbi = (multiboot_info_t *) boot_info;

  /* Load the module information.  */
  if (CHECK_FLAG (mbi->flags, 3))
    {
      module_t *mod = (module_t *) (uintptr_t) mbi->mods_addr;

      boot_module_count = mbi->mods_count;
      if (boot_module_count > BOOT_MODULES_MAX)
	{
	  printf ("WARNING: passed %d modules but only support %d!",
		  boot_module_count, BOOT_MODULES_MAX);
	  boot_module_count = BOOT_MODULES_MAX;
	}

      int i;
      for (i = 0; i < boot_module_count; i++)
	{
	  boot_modules[i].start = phys_to_kv (mod[i].mod_start);
	  boot_modules[i].end = phys_to_kv (mod[i].mod_end);
	  boot_modules[i].command_line = phys_to_kv (mod[i].string);
	}
    }
}

static void
memory_configure (void)
{
  multiboot_info_t *mbi = (multiboot_info_t *) boot_info;

  /* Reserve their memory.  */
  int i;
  for (i = 0; i < boot_module_count; i ++)
    {
      if (! memory_reserve (boot_modules[i].start, boot_modules[i].end,
			    i == 0 ? memory_reservation_system_executable
			    : memory_reservation_modules))
	panic ("Failed to reserve memory for boot module %d (%s).",
	       i, boot_modules[i].command_line);
      if (boot_modules[i].command_line
	  && ! memory_reserve ((uintptr_t) boot_modules[i].command_line,
			       (uintptr_t) boot_modules[i].command_line
			       + strlen (boot_modules[i].command_line),
			       i == 0 ? memory_reservation_system_executable
			       : memory_reservation_modules))
	panic ("Failed to reserve memory for boot module %d's "
	       "command line (%s).",
	       i, boot_modules[i].command_line);
    }

  /* Grab all available physical memory.  */
  do_debug (3)
    memory_reserve_dump ();

#define GB (UINT64_C(1) << 30)
  if (CHECK_FLAG (mbi->flags, 6))
    {
      /* phys_to_kv assumes that first_frame and last_frame are set up
	 correctly.  memory_add changes these.  To avoid triggering an
	 assert in phys_to_kv, we collect all the regions we will add
	 and then call memory_add.  */

      memory_map_t *mmap = (memory_map_t *) (uintptr_t) mbi->mmap_addr;
      int count = 0;
      for (mmap = (memory_map_t *) (uintptr_t) mbi->mmap_addr;
	   (uint64_t) mmap < mbi->mmap_addr + mbi->mmap_length;
	   mmap = (memory_map_t *) ((uint64_t) mmap
				    + mmap->size + sizeof (mmap->size)))
	if (mmap->type == 1)
	  {
	    count ++;

	    /* We need to do some acrobatics: physical memory is not
	       mapped to kernel virtual memory contiguously: the first
	       2GB of physical memory are mapped to the top 2 GB of
	       virtual memory and the next 62 GB of physical are mapped
	       to the first 62 GB of the top 64GB.  We need to do this
	       because we compile with -mcmodel=kernel.  */
	    if (mmap->base_addr < 2 * GB
		&& mmap->base_addr + mmap->length > 2 * GB)
	      count ++;
	  }

      struct
      {
	void *start;
	void *end;
      } regions[count], *region = &regions[0], *r;

      int nr;
      for (mmap = (memory_map_t *) (uintptr_t) mbi->mmap_addr;
	   (uint64_t) mmap < mbi->mmap_addr + mbi->mmap_length;
	   mmap = (memory_map_t *) ((uint64_t) mmap
				    + mmap->size + sizeof (mmap->size)))
	if (mmap->type == 1)
	  {
	    /* Round up to a multiple of 4k.  */
	    uint64_t s = (mmap->base_addr + PAGESIZE - 1) & ~(PAGESIZE - 1);
	    /* Round down to a multiple of 4k.  */
	    uint64_t e = (mmap->base_addr + mmap->length) & ~(PAGESIZE - 1);
	    
	    region->start = phys_to_kv (s);
	    if (s < 2 * GB && e > 2 * GB)
	      {
		region->end = phys_to_kv (2 * GB - 1);
		region ++;
		region->start = phys_to_kv (2 * GB);
	      }
	    region->end = phys_to_kv (e - 1);

	    region ++;
	  }

      for (r = &regions[0]; r != region; r ++)
	memory_add ((uintptr_t) r->start, (uintptr_t) r->end);
    }
  else if (CHECK_FLAG (mbi->flags, 0))
    {
      /* Refer to the comments above to understand what is going on
	 here.  */
      struct
      {
	void *start;
	void *end;
      } regions[3], *region = &regions[0], *r;

#define LOWER_MEMORY_START 0
      if (mbi->mem_lower)
	{
	  uintptr_t mem = mbi->mem_lower * 1024;
	  mem &= ~(PAGESIZE - 1);

	  region->start = phys_to_kv (LOWER_MEMORY_START);
	  region->end = phys_to_kv (LOWER_MEMORY_START + mem - 1);
	  region ++;
	}
#define UPPER_MEMORY_START (1024 * 1024)
      if (mbi->mem_upper)
	{
	  uintptr_t mem = mbi->mem_upper * 1024;
	  mem &= ~(PAGESIZE - 1);

	  if (UPPER_MEMORY_START + mem > 2 * GB)
	    {
	      region->start = phys_to_kv (UPPER_MEMORY_START);
	      region->end = phys_to_kv (2 * GB - 1);
	      region ++;

	      region->start = phys_to_kv (2 * GB);
	      region->end = phys_to_kv (UPPER_MEMORY_START + mem - 1);
	      region ++;
	    }
	  else
	    {
	      region->start = phys_to_kv (UPPER_MEMORY_START);
	      region->end = phys_to_kv (UPPER_MEMORY_START + mem - 1);
	      region ++;
	    }

	  for (r = &regions[0]; r != region; r ++)
	    memory_add ((uintptr_t) r->start, (uintptr_t) r->end);
	}
    }

  zalloc_dump_zones (__func__);

  printf ("memory: %lx-%lx\n", first_frame, last_frame);
}

void
arch_bootstrap (void)
{
  /* We wait until now to dump the multiboot infor structure as this
     is the first function called after the output device has been
     configured.  */
  debug_dump ();

  /* setup gdt (also does syscall/sysret setup) */
  gdt_init ();

  /* setup tss */
  tss_init ();

  /* setup idt */
  idt_init ();

  /* setup pic XXX move to platform */
  pic_init ();

  /* Reserve the binary.  */
  extern char _kernel_proper_start, _kernel_proper_end;
  if (! memory_reserve ((uintptr_t) &_kernel_proper_start,
			(uintptr_t) &_kernel_proper_end,
			memory_reservation_self))
    panic ("Failed to reserve memory for self.");

  /* Find the modules.  */
  find_components ();

  memory_configure ();

  vm_init ();

  /* Enable interrupts.  */
  asm ("sti");
}


/* XXX move somewhere better */
void
arch_sleep (uint64_t n)
{
  panic ("not implemented: arch_sleep");
}
