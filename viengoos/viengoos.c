/* viengoos.c - Main file for viengoos.
   Copyright (C) 2007, 2008 Free Software Foundation, Inc.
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

#if HAVE_CONFIG_H
#include <config.h>
#endif

//#include "mutex.h"

#ifndef NDEBUG
//struct ss_lock_trace ss_lock_trace[SS_LOCK_TRACE_COUNT];
int ss_lock_trace_count;
#endif

#include <assert.h>
#include <unistd.h>
#include <alloca.h>
#include <string.h>
#include <stdlib.h>

//#include <hurd/startup.h>
#include <hurd/stddef.h>
#include <viengoos/thread.h>
//#include <hurd/as.h>

//#include <process-spawn.h>

#include "arch.h"
#include "viengoos.h"
//#include "sigma0.h"
#include "memory.h"
#include "boot-modules.h"
//#include "cap.h"
//#include "object.h"
//#include "activity.h"
//#include "thread.h"
//#include "server.h"
#include "shutdown.h"
#include "output.h"
#include "zalloc.h"
#include "ager.h"


#define BUG_ADDRESS	"<bug-hurd@gnu.org>"

/* The program name.  */
char *program_name = "viengoos";

/* The following must be defined and are used to calculate the extents
   of the laden binary itself.  _END is one more than the address of
   the last byte.  */
extern char _start;
extern char _end;

static struct output_driver output_device;


static void
parse_args (int argc, char *argv[])
{
  int i = 1;

  while (i < argc)
    {
      if (!strcmp (argv[i], "--usage"))
	{
	  i++;
	  printf ("Usage %s [OPTION...]\n", argv[0]);
	  printf ("Try `%s --help' for more information\n", program_name);
	  shutdown_machine ();	  
	}
      else if (!strcmp (argv[i], "--help"))
	{
	  struct output_driver **drv = output_drivers;

	  i++;
	  printf ("Usage: %s [OPTION...]\n"
		  "\n"
		  "Boot the Hurd system and wrap the L4 privileged system "
		  "calls.\n"
		  "\n"
		  "  -o, --output DRV  use output driver DRV\n"
		  "  -D, --debug LEVEL enable debug output (1-5)"
#ifdef DEBUG_ELIDE
		  " (disabled)"
#endif
		  "\n"
		  "  -h, --halt        halt the system at error (default)\n"
		  "  -r, --reboot      reboot the system at error\n"
		  "\n"
		  "      --usage       print out some usage information and "
		  "exit\n"
		  "      --help        display this help and exit\n"
		  "      --version     output version information and exit\n"
		  "\n", argv[0]);

	  printf ("Valid output drivers are: ");
	  while (*drv)
	    {
	      printf ("%s", (*drv)->name);
	      if (drv == output_drivers)
		printf (" (default)");
	      drv++;
	      if (*drv && (*drv)->name)
		printf (", ");
	      else
		printf (".\n\n");
	    }

	  printf ("Report bugs to " BUG_ADDRESS ".\n");
	  shutdown_machine ();	  
	}
      else if (!strcmp (argv[i], "--version"))
	{
	  i++;
	  printf ("%s " PACKAGE_VERSION "\n", program_name);
	  shutdown_machine ();	  
	}
      else if (!strcmp (argv[i], "-o") || !strcmp (argv[i], "--output"))
	{
	  i++;
	  if (!output_init (&output_device, argv[i], true))
	    panic ("Unknown output driver %s", argv[i]);
	  i++;
	}
      else if (!strcmp (argv[i], "-h") || !strcmp (argv[i], "--halt"))
	{
	  i++;
	  shutdown_reset = 0;
	}
      else if (!strcmp (argv[i], "-r") || !strcmp (argv[i], "--reset"))
	{
	  i++;
	  shutdown_reset = 1;
	}
      else if (!strcmp (argv[i], "-D") || !strcmp (argv[i], "--debug"))
	{
	  i++;
	  if (! ('0' <= argv[i][0] && argv[i][0] <= '9'))
	    panic ("Option -D expects an integer argument");
#ifndef DEBUG_ELIDE
	  output_debug = strtol (argv[i], (char **) NULL, 10);
#endif
	  i++;
	}
      else if (argv[i][0] == '-')
	panic ("Unsupported option %s", argv[i]);
      else
	panic ("Invalid non-option argument %s", argv[i]);
    }
}

struct thread *
system_task_load (void)
{
#if 0
  const char *const argv[] = { boot_modules[0].command_line, NULL };
  struct thread *thread;
  thread = process_spawn (VG_ADDR_VOID,
			  (void *) boot_modules[0].start,
			  (void *) boot_modules[0].end,
			  argv, NULL,
			  true);

  /* Free the associated memory.  */
  memory_reservation_clear (memory_reservation_system_executable);

  return thread;
#endif
  return 0;
}

void
ager_start (void)
{
#if 0
  const int stack_size = PAGESIZE * 32;
  void *stack = (void *) zalloc (stack_size);
  /* XXX: We assume the stack grows down.  */
  void *sp = stack + stack_size;

  /* Push the return address onto the stack.  */
  /* XXX: We assume the stack grows down and we assume that the stack
     has the normal x86 layout.  */
  sp -= sizeof (uintptr_t);
  * (uintptr_t *) sp = 0;

  l4_thread_id_t tid = l4_global_id (l4_thread_no (l4_myself ()) + 1,
				     l4_version (l4_myself ()));

  int ret = l4_thread_control (tid, l4_myself (),
			       l4_myself (),
			       l4_myself (),
			       (void *) _L4_utcb_base () + l4_utcb_size ());
  if (! ret)
    panic ("Could not create ager thread (id=%x.%x): %s",
	   l4_thread_no (tid), l4_version (tid),
	   l4_strerror (l4_error_code ()));

  
  debug (1, "Created ager: %x", tid);

  ager_tid = tid;

  l4_thread_id_t targ = tid;
  uintptr_t control = _L4_XCHG_REGS_CANCEL_IPC
    | _L4_XCHG_REGS_SET_SP | _L4_XCHG_REGS_SET_IP;
  uintptr_t dummy = 0;
  uintptr_t sp_arg = (uintptr_t) sp;
  uintptr_t ip = (uintptr_t) ager_loop;
  _L4_exchange_registers (&targ, &control, &sp_arg, &ip,
			  &dummy, &dummy, &dummy);
  if (targ == l4_nilthread)
    panic ("Failed to start ager thread (id=%x.%x): %s",
	   l4_thread_no (tid), l4_version (tid),
	   l4_strerror (l4_error_code ()));
#endif
}

static void bootstrap (void) __attribute__ ((noinline));

static void
bootstrap (void)
{
#if 0
  object_init ();

  ager_start ();

  /* Load the system task.  */
  struct thread *thread = system_task_load ();

#if 0
  /* Discard every second page to try and catch out of bounds errors.
     After this point, there will be no unallocated frames that are
     consecutive in memory.  */
  int discarded = 0;

  void discard (void *f)
  {
    l4_flush (l4_fpage ((l4_word_t) f, PAGESIZE));
    discarded ++;
  }


  uintptr_t size;
  for (size = 1 << (sizeof (uintptr_t) * 8 - 1); size > PAGESIZE; size >>= 1)
    {
      void *chunk;
      while ((chunk = zalloc (size)))
	{
	  void *f = chunk;
	  void *end = chunk + size;

	  /* Discard the first page.  */
	  discard (f);
	  f += PAGESIZE;

	  while (end - f >= 2 * PAGESIZE)
	    {
	      /* Release the second.  */
	      zfree (f, PAGESIZE);
	      f += PAGESIZE;

	      discard (f);
	      f += PAGESIZE;
	    }

	  if (f < end)
	    {
	      assert (f + PAGESIZE == end);
	      discard (f);
	    }
	}
    }

  debug (0, DEBUG_BOLD ("Discarded %d pages"), discarded);
#endif

  /* MEMORY_TOTAL is the total number of frames in the system.  We
     need to know the number of frames that are available to user
     tasks.  This is the sum of the free memory plus that which is
     already allocated to activities.  So far, there is only the root
     activity.  */
  memory_total = zalloc_memory + root_activity->frames_total;
#endif
}

int
main (int argc, char *argv[])
{
  parse_args (argc, argv);

  debug (1, "%s " PACKAGE_VERSION, program_name); /* print hello message */

  arch_bootstrap ();

  /* Bootstrap the system.  */
  bootstrap ();

  // TODO
#if 0
  /* And, start serving requests.  */
  server_loop ();
#endif
}
#if HAVE_CONFIG_H
#include <config.h>
#endif

#ifndef RM_INTERN
static void
io_buffer_flush (struct io_buffer *buffer)
{
  if (buffer->len == 0)
    return;

  rm_write (*buffer);
  buffer->len = 0;
}

static void
io_buffer_append (struct io_buffer *buffer, int chr)
{
  if (buffer->len == sizeof (buffer->data))
    io_buffer_flush (buffer);

  buffer->data[buffer->len ++] = chr;
}
#endif

/* Print the single character CHR on the output device.  */
int
s_putchar (int chr)
{
#if defined(RM_INTERN) || defined(_L4_TEST_ENVIRONMENT)
  /* For Viengoos, use driver putchar routine.  For the test
     environment, just use the stdio putchar.  */
  extern int putchar (int chr);

  return putchar (chr);
#else
  struct io_buffer buffer;
  buffer.len = 1;
  buffer.data[0] = chr;
  rm_write (buffer);
  return 0;
#endif
}

int
s_cputs (int (*putchar) (int), const char *str)
{
  while (*str != '\0')
    putchar (*(str++));

  putchar ('\n');

  return 0;
}


int
s_puts (const char *str)
{
#ifndef RM_INTERN
  struct io_buffer buffer;
  buffer.len = 0;

  int putchar (int chr)
  {
    io_buffer_append (&buffer, chr);
    return 0;
  }
#endif

  int ret = s_cputs (putchar, str);

#ifndef RM_INTERN
  io_buffer_flush (&buffer);
#endif

  return ret;
}

/* Output format flags.  */
#define FLAG_LONGLONG	(1 << 0)
#define FLAG_PAD_ZERO	(1 << 1)
#define FLAG_BASE	(1 << 2)
#define FLAG_UPPERCASE	(1 << 3)
#define FLAG_LONG       (1 << 4)

static void
print_nr (unsigned long long nr, int base, int precision, unsigned int flags)
{
  static char *digits;
  char str[30];
  int i = 0;

  digits = (flags & FLAG_UPPERCASE) ? "0123456789ABCDEF" : "0123456789abcdef";

  if (flags & FLAG_BASE)
    {
      if (base == 16)
	{
	  putchar ('0');
	  putchar ((flags & FLAG_UPPERCASE) ? 'X' : 'x');
	}
      else if (base == 8)
	putchar ('0');
    }

  do
    {
      str[i++] = digits[nr % base];
      nr = nr / base;
    }
  while (nr);

  if (precision >= sizeof (str))
    precision = sizeof (str);
      
  while (i < precision)
    str[i++] = (flags & FLAG_PAD_ZERO) ? '0' : ' ';

  i--;
  while (i >= 0)
    putchar (str[i--]);
}
  

static void
print_signed_nr (long long nr, int base, int precision, unsigned int flags)
{
  unsigned long long unr;

  if (nr < 0)
    {
      putchar ('-');
      unr = -nr;
    }
  else
    unr = nr;

  print_nr (unr, base, precision, flags);
}

int
s_cvprintf (int (*putchar) (int), const char *fmt, va_list ap)
{
  int precision = 0;
  unsigned int flags = 0;
  bool done;

  const char *p = fmt;

  while (*p != '\0')
    {
      const char *startp;

      if (*p != '%')
	{
	  putchar (*(p++));
	  continue;
	}
      p++;

      startp = p;
      flags = 0;
      precision = 0;
      done = false;

      while (*p && !done)
	{  
	  switch (*p)
	    {
	    case '%':
	      putchar ('%');
	      p++;
	      done = true;
	      break;

	    case '#':
	      flags |= FLAG_BASE;
	      p++;
	      break;

	    case '0':
	      flags |= FLAG_PAD_ZERO;
	      p++;
	      break;

	    case '1':
	    case '2':
	    case '3':
	    case '4':
	    case '5':
	    case '6':
	    case '7':
	    case '8':
	    case '9':
	      while (*p >= '0' && *p <= '9')
		{
		  precision = precision * 10;
		  precision += *(p++) - '0';
		}
	      break;

	    case 'l':
	      p++;
	      if (*p == 'l')
		{
		  p++;
		  flags |= FLAG_LONGLONG;
		}
	      else
		flags |= FLAG_LONG;
	      break;

	    case 'o':
	      if (flags & FLAG_LONGLONG)
		print_nr (va_arg (ap, unsigned long long), 8,
			  precision, flags);
	      else if (flags & FLAG_LONG)
		print_nr (va_arg (ap, unsigned long), 8,
			  precision, flags);
	      else
		print_nr (va_arg (ap, unsigned int), 8, precision, flags);
	      p++;
	      done = true;
	      break;
	      
	    case 'd':
	    case 'i':
	      if (flags & FLAG_LONGLONG)
		print_signed_nr (va_arg (ap, long long), 10,
				 precision, flags);
	      else if (flags & FLAG_LONG)
		print_signed_nr (va_arg (ap, long), 10,
				 precision, flags);
	      else
		print_signed_nr (va_arg (ap, int), 10, precision, flags);
	      p++;
	      done = true;
	      break;
	      
	    case 'X':
	      flags |= FLAG_UPPERCASE;
	      /* Fall-through.  */
	    case 'x':
	      if (flags & FLAG_LONGLONG)
		print_nr (va_arg (ap, unsigned long long), 16,
			  precision, flags);
	      else if (flags & FLAG_LONG)
		print_nr (va_arg (ap, unsigned long), 16,
			  precision, flags);
	      else
		print_nr (va_arg (ap, unsigned int), 16, precision, flags);
	      p++;
	      done = true;
	      break;
	      
	    case 'u':
	      if (flags & FLAG_LONGLONG)
		print_nr (va_arg (ap, unsigned long long), 10,
			  precision, flags);
	      else if (flags & FLAG_LONG)
		print_nr (va_arg (ap, unsigned long), 10,
			  precision, flags);
	      else
		print_nr (va_arg (ap, unsigned int), 10, precision, flags);
	      p++;
	      done = true;
	      break;
	      
	    case 'c':
	      putchar (va_arg (ap, int));
	      p++;
	      done = true;
	      break;
	      
	    case 's':
	      {
		char *str = va_arg (ap, char *);
		while (*str)
		  putchar (*(str++));
	      }
	      p++;
	      done = true;
	      break;
	      
	    case 'P':
	      flags |= FLAG_UPPERCASE;
	      /* Fall-through.  */
	    case 'p':
	      flags |= FLAG_BASE;
	      print_nr ((uintptr_t) va_arg (ap, void *), 16,
			precision, flags);
	      p++;
	      done = true;
	      break;
	      
	    default:
	      putchar ('%');
	      p++;
	      while (startp < p)
		putchar (*(startp++));
	      done = true;
	      break;
	    }
	}
    }

  return 0;




#if 0
  const char *p = fmt;

  while (*p != '\0')
    {
      if (*p != '%')
	{
	  putchar (*(p++));
	  continue;
	}

      p++;
      switch (*p)
	{
	case '%':
	  putchar ('%');
	  p++;
	  break;

	case 'l':
	  p++;
	  if (*p != 'l')
	    {
	      putchar ('%');
	      putchar ('l');
	      putchar (*(p++));
	      continue;
	    }
	  p++;
	  switch (*p)
	    {
	    case 'o':
	      print_nr (putchar, va_arg (ap, unsigned long long), 8);
	      p++;
	      break;

	    case 'd':
	    case 'i':
	      print_signed_nr (putchar, va_arg (ap, long long), 10);
	      p++;
	      break;

	    case 'x':
	    case 'X':
	      print_nr (putchar, va_arg (ap, unsigned long long), 16);
	      p++;
	      break;

	    case 'u':
	      print_nr (putchar, va_arg (ap, unsigned long long), 10);
	      p++;
	      break;

	    default:
	      putchar ('%');
	      putchar ('l');
	      putchar ('l');
	      putchar (*(p++));
	      break;
	    }
	  break;

	case 'o':
	  print_nr (putchar, va_arg (ap, unsigned int), 8);
	  p++;
	  break;

	case 'd':
	case 'i':
	  print_signed_nr (putchar, va_arg (ap, int), 10);
	  p++;
	  break;

	case 'x':
	case 'X':
	  print_nr (putchar, va_arg (ap, unsigned int), 16);
	  p++;
	  break;

	case 'u':
	  print_nr (putchar, va_arg (ap, unsigned int), 10);
	  p++;
	  break;

	case 'c':
	  putchar (va_arg (ap, int));
	  p++;
	  break;

	case 's':
	  {
	    char *str = va_arg (ap, char *);
	    if (str)
	      while (*str)
		putchar (*(str++));
	    else
	      {
		putchar ('N');
		putchar ('U');
		putchar ('L');
		putchar ('L');
	      }
	  }
	  p++;
	  break;

	case 'p':
	  print_nr (putchar, (unsigned int) va_arg (ap, void *), 16);
	  p++;
	  break;

	default:
	  putchar ('%');
	  putchar (*p);
	  p++;
	  break;
	}
    }

  return 0;
#endif
}

int
s_vprintf (const char *fmt, va_list ap)
{
#ifndef RM_INTERN
  struct io_buffer buffer;
  buffer.len = 0;

  int putchar (int chr)
  {
    io_buffer_append (&buffer, chr);
    return 0;
  }
#endif

  int ret = s_cvprintf (putchar, fmt, ap);

#ifndef RM_INTERN
  io_buffer_flush (&buffer);
#endif

  return ret;
}

int
s_cprintf (int (*putchar) (int), const char *fmt, ...)
{
  va_list ap;

  va_start (ap, fmt);
  int r = s_cvprintf (putchar, fmt, ap);
  va_end (ap);
  return r;
}

int
s_printf (const char *fmt, ...)
{
#ifndef RM_INTERN
  struct io_buffer buffer;
  buffer.len = 0;

  int putchar (int chr)
  {
    io_buffer_append (&buffer, chr);
    return 0;
  }
#endif

  va_list ap;

  va_start (ap, fmt);
  int r = s_cvprintf (putchar, fmt, ap);
  va_end (ap);

#ifndef RM_INTERN
  io_buffer_flush (&buffer);
#endif

  return r;
}
