/* scheduler.c - Scheduler implementation.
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

#include "scheduler.h"
#include "thread.h"
#include "vm.h"
#include "debug.h"
#include "timer.h"

/* 100 milliseconds.  */
#define TS (100 * 1000 * 1000)

struct thread *current_thread;
/* When CURRENT_THREAD was scheduled.  */
static uint64_t quantum_start;

static struct thread_queue_list run_queue;
static struct thread_queue_list no_time_queue;

/* The tick the last time allowances were distributed.  */
static uint64_t last_payout;

static void
deschedule_current_thread (bool suspend)
{
  assert (current_thread);
  assert (current_thread->state == THREAD_RUNNING);

  int delta = time_data.ns_since_boot - quantum_start;
  current_thread->time -= delta;
  current_thread->total_time += delta;
  if (suspend)
    current_thread->state = THREAD_SUSPENDED;
  else
    {
      current_thread->state = THREAD_RUNNABLE;

      if (current_thread->time > 0)
	thread_queue_list_enqueue (&run_queue, current_thread);
      else
	thread_queue_list_enqueue (&no_time_queue, current_thread);
    }

  current_thread = NULL;
}

void
schedule (struct thread *thread)
{
  if (current_thread)
    /* See if the current thread has exceeded its allowance.  */
    {
      if (time_data.ns_since_boot - quantum_start >= current_thread->time)
	{
	  debug (5, OBJECT_NAME_FMT ": Quantum up.",
		 OBJECT_NAME_PRINTF ((struct vg_object *) current_thread));
	  deschedule_current_thread (false);
	}
    }

  if (! thread && current_thread)
    /* We don't have to switch and the current thread hasn't exceed
       its allowance.  Keep it on the CPU.  */
    return;

  if (! thread)
    {
      thread = thread_queue_list_dequeue (&run_queue);
      if (thread)
	assert (thread->state == THREAD_RUNNABLE);
    }

  if (! thread)
    /* Refill all ready threads' allowances and move them to the run
       queue.  */
    {
      debug (5, "Allocating time at %ld.", time_data.ns_since_boot);

      assert (! current_thread);
      assert (! thread_queue_list_head (&run_queue));

      last_payout = time_data.ns_since_boot;

      struct thread *t;
      for (t = thread_queue_list_head (&no_time_queue);
	   t;
	   t = thread_queue_list_next (t))
	{
	  assert (t->time <= 0);

	  t->time += TS;
	  if (t->time > TS)
	    t->time = TS;

	  t->last_payout = last_payout;
	}

      thread_queue_list_move (&run_queue, &no_time_queue);

      thread = thread_queue_list_dequeue (&run_queue);
    }

  if (current_thread)
    deschedule_current_thread (false);

  if (! thread)
    return;

  static struct thread *last_thread;
  if (last_thread != thread)
    {
      debug (5, OBJECT_NAME_FMT ": Scheduling (ip: %p) (%d ready).",
	     OBJECT_NAME_PRINTF ((struct vg_object *) thread),
	     thread_ip (thread),
	     thread_queue_list_count (&run_queue)
	     + thread_queue_list_count (&no_time_queue));
      last_thread = thread;
    }

  quantum_start = time_data.ns_since_boot;

  /* Mark THREAD as running.  */
  thread->state = THREAD_RUNNING;

  vm_as_install (thread);
  current_thread = thread;
}

void
thread_make_runnable (struct thread *thread)
{
  if (thread->state == THREAD_SUSPENDED)
    {
      debug (5, "%p made "OBJECT_NAME_FMT" runnable.",
	     __builtin_return_address (0),
	     OBJECT_NAME_PRINTF (thread));

      if (thread->last_payout != last_payout)
	{
	  thread->time = TS;
	  thread->last_payout = last_payout;
	}

      if (thread->time > 0)
	thread_queue_list_enqueue (&run_queue, thread);
      else
	thread_queue_list_enqueue (&no_time_queue, thread);

      thread->state = THREAD_RUNNABLE;
    }
  else
    assert (thread->state == THREAD_RUNNABLE
	    || thread->state == THREAD_RUNNING);
}

void
thread_suspend (struct thread *thread)
{
  switch (thread->state)
    {
    case THREAD_SUSPENDED:
      break;

    case THREAD_RUNNING:
      assert (current_thread == thread);
      deschedule_current_thread (true);
      schedule (NULL);
      break;

    case THREAD_RUNNABLE:
      assert (current_thread != thread);
      thread->state = THREAD_SUSPENDED;
      thread_queue_list_unlink (&run_queue, thread);
      break;
    }
}

static void
run_queue_dump (int argc, char *argv[])
{
  printf ("Current thread: ");
  if (current_thread)
    printf (OBJECT_NAME_FMT,
	    OBJECT_NAME_PRINTF ((struct vg_object *) current_thread));
  else
    printf ("NULL");
  putchar ('\n');

  struct thread *thread;
  for (thread = thread_queue_list_head (&run_queue);
       thread;
       thread = thread_queue_list_next (thread))
    printf (OBJECT_NAME_FMT"%s",
	    OBJECT_NAME_PRINTF ((struct vg_object *) thread),
	    thread_queue_list_next (thread) ? ", " : "\n");

  for (thread = thread_queue_list_head (&no_time_queue);
       thread;
       thread = thread_queue_list_next (thread))
    printf (OBJECT_NAME_FMT"%s",
	    OBJECT_NAME_PRINTF ((struct vg_object *) thread),
	    thread_queue_list_next (thread) ? ", " : "\n");
}

static struct debug_command debug_command =
  {
    "run-queue",
    'q',
    "Print the threads on the run queue.",
    run_queue_dump,
  };

void
scheduler_bootstrap (void)
{
  debug_register (&debug_command);
}
