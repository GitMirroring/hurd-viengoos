/* ia32-cmain.c - Startup code for the ia32.
   Copyright (C) 2003, 2007 Free Software Foundation, Inc.
   Written by Marcus Brinkmann.

   This file is part of the GNU Hurd.

   The GNU Hurd is free software; you can redistribute it and/or
   modify it under the terms of the GNU General Public License as
   published by the Free Software Foundation; either version 2, or (at
   your option) any later version.

   The GNU Hurd is distributed in the hope that it will be useful, but
   WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software
   Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111, USA. */

#if HAVE_CONFIG_H
#include <config.h>
#endif

#include <alloca.h>
#include <stdint.h>

#include <hurd/stddef.h>

#include <l4/globals.h>
#include <l4/init.h>
#include <l4/stubs.h>
#include <l4/stubs-init.h>

#include "viengoos.h"
#include "multiboot.h"
#include "boot-modules.h"


/* Check if the bit BIT in FLAGS is set.  */
#define CHECK_FLAG(flags,bit)	((flags) & (1 << (bit)))


/* Initialize libl4, setup the argument vector, and pass control over
   to the main function.  */
void
cmain (void)
{
  multiboot_info_t *mbi;
  int argc = 0;
  char **argv = 0;

  l4_init ();
  l4_init_stubs ();

  mbi = (multiboot_info_t *) l4_boot_info ();
  debug (3, "Multiboot Info: %p", mbi);

  if (CHECK_FLAG (mbi->flags, 3) && mbi->mods_count > 0)
    {
      /* A command line is available.  */
      module_t *mod = (module_t *) mbi->mods_addr;
      char *str = (char *) mod[0].string;
      int nr = 0;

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
      argv = alloca (sizeof (char *) * (argc + 1));

      /* Second time around we fill in the argv.  */
      str = (char *) mod[0].string;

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
      argv[0] = (char *) program_name;
      argv[1] = 0;
    }

  /* Now invoke the main function.  */
  main (argc, argv);

  /* Never reached.  */
}

void
find_components (void)
{
  multiboot_info_t *mbi = (multiboot_info_t *) l4_boot_info ();

  /* Load the module information.  */
  if (CHECK_FLAG (mbi->flags, 3))
    {
      module_t *mod = (module_t *) mbi->mods_addr;
      /* Skip the entry for the rootserver.  */
      mod++;

      boot_module_count = mbi->mods_count - 1;
      if (boot_module_count > BOOT_MODULES_MAX)
	{
	  printf ("WARNING: passed %d modules but only support %d!",
		  boot_module_count, BOOT_MODULES_MAX);
	  boot_module_count = BOOT_MODULES_MAX;
	}

      int i;
      for (i = 0; i < boot_module_count; i++)
	{
	  boot_modules[i].start = mod[i].mod_start;
	  boot_modules[i].end = mod[i].mod_end;
	  boot_modules[i].command_line = (char *) mod[i].string;
	}
    }
}

l4_thread_id_t viengoos_tid;
l4_thread_id_t ager_tid;
void
arch_bootstrap (void)
{
  s_printf ("If the following fails, you failed to patch L4 or libl4.  "
	    "Reread the README.\n");
  printf ("global id: %x\n", l4_my_global_id ());
  viengoos_tid = l4_myself ();

  /* Reserve the rm binary.  */
  if (! memory_reserve ((uintptr_t) &_start, (uintptr_t) &_end,
			memory_reservation_self))
    panic ("Failed to reserve memory for self.");

  /* Find the modules.  */
  find_components ();

  memory_configure ();
}

static void
memory_configure (void)
{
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
  memory_grab ();

  printf ("memory: %x-%x\n", first_frame, last_frame);

  /* We need to ensure that the whole binary is faulted in.  sigma0 is
     only willing to page the first thread.  Since memory_configure
     only grabs otherwise unreserved memory and the binary is
     reserved, we either have to implement a pager for additional
     threads (e.g., the ager) or we just fault the binary in now.  The
     latter is the easiest solution.  */
  l4_word_t p;
  for (p = (l4_word_t) &_start; p < (l4_word_t) &_end; p += PAGESIZE)
    * (volatile l4_word_t *) p = *(l4_word_t *)p;

  /* After this point, we should never fault.  */
  l4_set_pager (l4_nilthread);
}

static void
memory_grab (void)
{
  bool first = true;

  void add (uintptr_t addr, uintptr_t length)
    {
      if (first || addr < first_frame)
	first_frame = addr;
      if (first || addr + length - PAGESIZE > last_frame)
	last_frame = addr + length - PAGESIZE;
      if (first)
	first = false;

      memory_add (addr, addr + length - 1);
    }

#ifdef _L4_TEST_ENVIRONMENT
#define SIZE 8 * 1024 * 1024
  void *m = mmap (NULL, SIZE, PROT_READ | PROT_WRITE,
		  MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
  if (m == MAP_FAILED)
    panic ("No memory: %m");
  assert_perror (errno);
  add ((uintptr_t) m, SIZE);

#else
  uintptr_t s;
  l4_fpage_t fpage;

#if 0
  /* We need the dirty bits at a page granularity due to our own
     references.  This unfortunately means no large pages.  */

  /* Try with the largest fpage possible.  */
  for (s = L4_WORDSIZE - 1; s >= l4_min_page_size_log2 (); s --)
    ...;
#endif

  s = l4_min_page_size_log2 ();
  /* Keep getting pages of size 2^S.  */
  while (! l4_is_nil_fpage (fpage = sigma0_get_any (s)))
    /* FPAGE is an fpage of size 2^S.  Add each non-reserved base
       frame to the free list.  */
    add (l4_address (fpage), l4_size (fpage));
#endif

#ifndef NDEBUG
  do_debug (3)
    zalloc_dump_zones (__func__);
#endif
}
