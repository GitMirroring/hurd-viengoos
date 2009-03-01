/* ager.c - Ager loop implementation.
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

#ifdef USE_L4
# include <l4/space.h>
# include <l4/schedule.h>
#endif

#include "mutex.h"

#include <assert.h>
#include <profile.h>

#include "ager.h"
#include "viengoos.h"
#include "object.h"
#include "activity.h"
#include "zalloc.h"
#include "thread.h"
#include "pager.h"
#include "messenger.h"
#include "timer.h"
#include "scheduler.h"

#define MIN(x,y) ((x) < (y) ? (x) : (y))
#define MAX(x,y) ((x) > (y) ? (x) : (y))

/* A frame has a single claimant.  When a frame is shared among
   multiple activities, the first activity to access claims it (that
   is, that activity is accounted the frame).  To distribute the cost
   among all users, we charge a user proportional to the frequency of
   access.  This is achieved by periodically revoking access to the
   frame and transferring the claim to the next activity to access the
   frame.
   
   The unmapping is required as when there are multiple users and the
   main user no longer users the frame, the frame may remain active as
   other users continue to access it.  The main user will remain the
   claimant, however, as no minor faults will be observed (the frame
   is active).

   XXX: Currently, we unmap shared, mapped frames every every few
   seconds.  Unfortunately, this can lead to an attack whereby a
   malicious activity is able to freeload by carefully timing access
   to frames.  Instead, we should unmap based on a random
   distribution.  */

/* The frequency with which we assemble statistics.  */
#define FREQ (sizeof (((struct object_desc *)0)->age) * 8)

static int period;

static void
update_stats (void)
{
  ss_mutex_lock (&kernel_lock);
  profile_region (NULL);

  /* XXX: Update the statistics.  We need to average some of the
     fields including the number of active, inactive, clean and dirty
     pages.  Also, we need to calculate each activity's allocation, a
     damping factor and the pressure.  */
  void stats (struct activity *activity, uint32_t frames)
  {
    struct vg_activity_stats *s = ACTIVITY_STATS (activity);

    s->period = period / FREQ;

    s->clean /= FREQ;
    s->dirty /= FREQ;
    s->pending_eviction = activity->frames_pending_eviction;
    s->active_local /= FREQ;
    s->active = s->active_local;

    ACTIVITY_STATS (activity)->pressure +=
      ACTIVITY_STATS_LAST (activity)->pressure >> 1;
    ACTIVITY_STATS (activity)->pressure_local +=
      ACTIVITY_STATS_LAST (activity)->pressure_local >> 1;

    if (activity->frames_total > frames
	|| ACTIVITY_STATS (activity)->pressure)
      /* The number of allocated frames exceeds the activity's
	 entitlement.  Encourage it to deallocate.  */
      {
	/* The amount by which we decrease is proportional to
	   pressure.  */
	int dec = frames / 8;
	dec /= 5 - MIN (ACTIVITY_STATS (activity)->pressure, 4);

	debug (5, "Due to pressure (%d), decreasing frames available "
	       "to " OBJECT_NAME_FMT " from "PAGES_FMT" to "PAGES_FMT,
	       ACTIVITY_STATS (activity)->pressure,
	       OBJECT_NAME_PRINTF ((struct vg_object *) activity),
	       PAGES_PRINTF (frames), PAGES_PRINTF (frames - dec));

	frames -= dec;
      }

    ACTIVITY_STATS (activity)->available = frames;

    bool have_self = false;

    /* The list is sort lowest priority towards the head.  */
    struct activity *child
      = activity_children_list_tail (&activity->children);

    if (! child)
      /* No children.  There is no need to execute the below loop.  */
      ACTIVITY_STATS (activity)->available_local = frames;

    struct activity *p;
    for (;
	 child;
	 /* Only advance to the next child if we actually processed
	    CHILD.  (This can happen when we process ACTIVITY and that
	    has a lower priority than ACTIVITY).  Also do a round for
	    ACTIVITY if it happens to have the highest priority.  */
	 child = p ?: (have_self ? NULL : activity))
      {
	int priority
	  = child ? child->policy.sibling_rel.priority : 0;
	if (! have_self
	    && (activity->policy.child_rel.priority >= priority
		|| child == activity))
	  {
	    have_self = true;

	    /* ACTIVITY could be lower than CHILD.  */
	    priority = activity->policy.child_rel.priority;

	    if (child == activity)
	      child = NULL;
	  }


	/* Find the total allocated frames and weight for this
	   priority level.  */
	uint64_t weight = 0;
	uintptr_t alloced = 0;
	uintptr_t claimed = 0;
	uintptr_t disowned = 0;

	int activity_count = 0;

	void add (int w, int a)
	{
	  weight += w;
	  alloced += a;

	  activity_count ++;
	}

	if (activity->policy.child_rel.priority == priority)
	  add (activity->policy.child_rel.weight,
	       activity->frames_local);

	for (p = child;
	     p && p->policy.sibling_rel.priority == priority;
	     p = activity_children_list_prev (p))
	  {
	    claimed += ACTIVITY_STATS (p)->claimed;
	    disowned += ACTIVITY_STATS (p)->disowned;

	    add (p->policy.sibling_rel.weight,
		 p->frames_total);
	  }


	/* The amount by which the activities exceed their share.  */
	uintptr_t excess = 0;
	/* The amount that they are entitled to use but don't.  */
	uintptr_t unused = 0;

	void params (int my_weight, int my_alloc)
	{
	  uintptr_t share;
	  if (weight == 0)
	    share = 0;
	  else
	    share = ((uint64_t) frames * my_weight) / weight;

	  if (my_alloc > share)
	    excess += my_alloc - share;
	  else
	    unused += share - my_alloc;
	}

	if (activity->policy.child_rel.priority == priority)
	  params (activity->policy.child_rel.weight,
		  activity->frames_local);

	for (p = child;
	     p && p->policy.sibling_rel.priority == priority;
	     p = activity_children_list_prev (p))
	  params (p->policy.sibling_rel.weight, p->frames_total);


	/* Determine the amount of memory available to each
	   activity.  */

	uintptr_t comp_avail (struct activity *activity,
			      int my_weight, int my_alloced,
			      int my_claimed, int my_disowned)
	{
	  uintptr_t share;
	  if (weight == 0)
	    share = 0;
	  else
	    share = ((uint64_t) frames * my_weight) / weight;

	  uintptr_t avail = share;

	  /* The max of our share and our current allocation.  */
	  if (my_alloced > avail)
	    avail = my_alloced;


	  /* The number of frames this activity can steal from other
	     activities in this priority group (i.e., the frames other
	     activities have allocated in excess of their share).  */
	  uintptr_t could_steal = excess;
	  if (weight == 0)
	    could_steal = 0;
	  else
	    {
	      /* We can't steal from ourselves.  */
	      if (my_alloced > share)
		could_steal -= my_alloced - share;
	    }

	  /* If we steal, we steal relative to our current allocation.
	     Not relative to our current share.  Intuition: we are not
	     using anything, other takes are using our share.  What we
	     steal is our share.  If we added the amount to steal to
	     our share, we'd come up with twice our share.  */
	  if (my_alloced + could_steal > share)
	    avail = my_alloced + could_steal;


	  /* The number of frames that this activity can use, which
	     other activities in its priority group have (so far)
	     shown no interest in.  */
	  uintptr_t could_use = unused;
	  if (share >= my_alloced)
	    /* What everone else does not want minus what this
	       activity does not want, i.e., don't count its
	       contribution to unused twice.  */
	    could_use -= share - my_alloced;
	  else
	    {
	      /* The activity contributes nothing to the unused pool.
		 In fact, it is already using some of it.  Subtract
		 that.  */
	      if (unused > my_alloced - share)
		could_use -= my_alloced - share;
	      else
		could_use = 0;
	    }

	  avail += could_use;


	  /* Adjust for allocation trends.  */
	  int delta = (claimed - my_claimed) - (disowned - my_disowned);
	  if (my_alloced >= share && delta > 0)
	    /* This activity's allocation exceeds its share and other
	       activities have claimed more frames than they have
	       disowned.  Assume the same difference in the next
	       period and pay for it, proportionally.  */
	    {
	      if (weight > 0)
		avail -= ((uint64_t) delta * my_weight) / weight;
	      else if (avail > delta)
		avail -= delta;
	      else
		avail = 0;
	    }


	  uintptr_t free;
	  if (frames > alloced)
	    free = frames - alloced;
	  else
	    free = 0;

	  debug (5, "Period %"PRIdPTR": " OBJECT_NAME_FMT ": "
		 "alloced: "PAGES_FMT" of "PAGES_FMT"\n"
		 "  priority: %d, weight: %d/%"PRIdPTR", "
		 "prio group frames: "PAGES_FMT"\n"
		 "  claimed: "PAGES_FMT", disowned: "PAGES_FMT"\n"
		 "  share: "PAGES_FMT", excess: "PAGES_FMT", unused: "PAGES_FMT"\n"
		 "  could steal: "PAGES_FMT", could use: "PAGES_FMT"\n"
		 "  free: "PAGES_FMT", avail: "PAGES_FMT,
		 period / FREQ,
		 OBJECT_NAME_PRINTF ((struct vg_object *) activity),
		 PAGES_PRINTF (my_alloced), PAGES_PRINTF (alloced),
		 priority, my_weight, weight,
		 PAGES_PRINTF (frames),
		 PAGES_PRINTF (my_claimed), PAGES_PRINTF (my_disowned),
		 PAGES_PRINTF (share), PAGES_PRINTF (excess), PAGES_PRINTF (unused),
		 PAGES_PRINTF (could_steal), PAGES_PRINTF (could_use),
		 PAGES_PRINTF (free), PAGES_PRINTF (avail));
	  return avail;
	}

	if (activity->policy.child_rel.priority == priority)
	  {
	    int avail = comp_avail (activity,
				    activity->policy.child_rel.weight,
				    activity->frames_local,
				    0, 0);

	    if (activity->frames_local > avail
		|| ACTIVITY_STATS (activity)->pressure_local)
	      {
		/* The amount by which we decrease is proportional to
		   pressure.  */
		int dec = avail / 8;
		dec /= 5 - MIN (ACTIVITY_STATS (activity)->pressure_local, 4);

		debug (5, "Due to local pressure (%d), decreasing frames "
		       "available to " OBJECT_NAME_FMT " "
		       "from "PAGES_FMT" to "PAGES_FMT,
		       ACTIVITY_STATS (activity)->pressure_local,
		       OBJECT_NAME_PRINTF ((struct vg_object *) activity),
		       PAGES_PRINTF (avail), PAGES_PRINTF (avail - dec));

		avail -= dec;

		ACTIVITY_STATS (activity)->damping_factor
		  = -vg_msb (1024 * 1024 / PAGESIZE);
	      }
	    else if (activity->frames_total > 7 * (frames / 8))
	      /* The allocated amount is close to the available frames.
		 Encourage it not to allocate.  */
	      ACTIVITY_STATS (activity)->damping_factor = 0;
	    else
	      /* It can allocate.  */
	      ACTIVITY_STATS (activity)->damping_factor
		= vg_msb (1024 * 1024 / PAGESIZE);

	    ACTIVITY_STATS (activity)->available_local = avail;
	  }

	debug (5, "%d frames for %d activities with priority %d, "
	       "total weight: %"PRIdPTR", alloced: %"PRIdPTR", "
	       "excess: %"PRIdPTR,
	       frames, activity_count, priority, weight,
	       alloced, excess);

	for (p = child;
	     p && p->policy.sibling_rel.priority == priority;
	     p = activity_children_list_prev (p))
	  {
	    stats (p, comp_avail (p, p->policy.sibling_rel.weight,
				  p->frames_total,
				  ACTIVITY_STATS (p)->claimed,
				  ACTIVITY_STATS (p)->disowned));

	    struct vg_activity_stats *stats = ACTIVITY_STATS (activity);
	    struct vg_activity_stats *cstats = ACTIVITY_STATS (activity);

	    stats->clean += cstats->clean;
	    stats->dirty += cstats->dirty;
	    stats->pending_eviction += cstats->pending_eviction;
	    stats->active += cstats->active;
	    stats->became_active += cstats->became_active;
	    stats->became_inactive += cstats->became_inactive;
	    stats->evicted += cstats->evicted;
	  }

	if (frames > alloced)
	  frames -= alloced;
	else
	  frames = 0;
      }

    debug (5, OBJECT_NAME_FMT " (s: %d/%d; c: %d/%d): "
	   "%d/%d frames, %d/%d avail, %d free goal, %d bad_karma "
	   "(" OBJECT_NAME_FMT ")",
	   OBJECT_NAME_PRINTF ((struct vg_object *) activity),
	   activity->policy.sibling_rel.priority,
	   activity->policy.sibling_rel.weight,
	   activity->policy.child_rel.priority,
	   activity->policy.child_rel.weight,
	   activity->frames_local,
	   activity->frames_total,
	   ACTIVITY_STATS (activity)->available_local,
	   ACTIVITY_STATS (activity)->available,
	   activity->free_goal, activity->free_bad_karma,
	   OBJECT_NAME_PRINTF ((struct vg_object *) 
			       (activity->parent ?: root_activity)));

    activity->current_period ++;
    if (activity->current_period == VG_ACTIVITY_STATS_PERIODS + 1)
      activity->current_period = 0;

    memset (ACTIVITY_STATS (activity),
	    0, sizeof (*ACTIVITY_STATS (activity)));

    /* Wake anyone waiting for this statistic.  */
    struct messenger *messenger;
    object_wait_queue_for_each (activity, (struct vg_object *) activity,
				messenger)
      if (messenger->wait_reason == MESSENGER_WAIT_ACTIVITY_INFO
	  && (messenger->wait_reason_arg & vg_activity_info_stats)
	  && messenger->wait_reason_arg2 <= period / FREQ)
	{
	  object_wait_queue_unlink (activity, messenger);

	  /* XXX: Only return valid stat buffers.  */
	  struct vg_activity_info info;
	  info.event = vg_activity_info_stats;

	  int i;
	  for (i = 0; i < VG_ACTIVITY_STATS_PERIODS; i ++)
	    {
	      int period = activity->current_period - 1 - i;
	      if (period < 0)
		period = (VG_ACTIVITY_STATS_PERIODS + 1) + period;

	      info.stats.stats[i] = activity->stats[period];
	    }

	  info.stats.count = VG_ACTIVITY_STATS_PERIODS;

	  vg_activity_info_reply (root_activity, messenger, info);
	}
  }

  stats (root_activity, memory_total - PAGER_LOW_WATER_MARK - 200);

  profile_region_end ();
  ss_mutex_unlock (&kernel_lock);
}


void
ager (void)
{
  struct object_desc *desc;
  struct vg_object *object;

  int shared_unmapped = 0;

  int became_inactive = 0;
  int became_active = 0;
  int active = 0;
  int inactive = 0;

  ss_mutex_lock (&kernel_lock);
  profile_start ((uintptr_t) &ager, "ager", NULL);

  int frames = (last_frame - first_frame + PAGESIZE) / PAGESIZE;
  int frame;
  for (frame = 0; frame < frames; frame ++)
    {
      bool also_unmap = false;

      object = NULL;
      desc = &object_descs[frame];

      if (! desc->live)
	/* The object is not live.  */
	continue;
      if (desc->eviction_candidate)
	/* Eviction candidates are unmapped.  Don't waste our
	   time.  */
	continue;

      assertx (desc->activity,
	       "OID: " VG_OID_FMT " (%s), age: %d",
	       VG_OID_PRINTF (desc->oid), vg_cap_type_string (desc->type),
	       desc->age);

      object = object_desc_to_object (desc);

      if (period % FREQ == 0 && desc->shared)
	/* We periodically unmap shared frames and mark them as
	   floating.  See above for details.  */
	{
	  if (desc->type == vg_cap_page)
	    /* We only unmap the object if it is a page.  No
	       other objects are actually mapped to users.  */
	    {
	      also_unmap = true;
	      shared_unmapped ++;
	    }
	  desc->floating = true;
	  /* Mark it as unshared.  If multiple principles use it, it
	     will again be marked as shared.  However, until then,
	     don't repeatedly unmap it.  That's just a waste.  */
	  desc->shared = false;
	}

      /* Update the status bits.  If ALSO_UNMAP is true, also unmap
	 the object.  */
      vm_object_revoke (desc, also_unmap ? MEM_RWX : 0);

      int dirty = desc->recently_dirty;
      desc->recently_dirty = 0;
      int referenced = desc->recently_referenced;
      desc->recently_referenced = 0;

      if (dirty)
	debug (5, "%p is dirty", object_desc_to_object (desc));

      if (dirty)
	/* Dirty implies referenced.  */
	assert (referenced);

      if (object_active (desc))
	/* The object was active.  */
	{
	  assert (desc->activity);
	  assert (desc->age);

	  object_age (desc, referenced);

	  if (! object_active (desc))
	    /* The object has become inactive and needs to be
	       moved.  */
	    {
	      ACTIVITY_STATS (desc->activity)->became_inactive ++;

	      became_inactive ++;
	      inactive ++;

	      /* Detach from active list and reattach to
		 inactive list.  */
	      int priority = desc->policy.priority;
	      activity_list_unlink
		(&desc->activity->frames[priority].active, desc);
	      activity_list_enqueue
		(&desc->activity->frames[priority].inactive, desc);
	    }
	  else
	    {
	      ACTIVITY_STATS (desc->activity)->active ++;
	      active ++;
	    }
	}
      else
	/* The object was inactive.  */
	{
	  object_age (desc, referenced);

	  if (referenced)
	    /* The object has become active.  */
	    {
	      ACTIVITY_STATS (desc->activity)->became_active ++;

	      became_active ++;
	      active ++;

	      /* Detach from inactive list and reattach to the
		 active list.  */
	      int priority = desc->policy.priority;
	      activity_list_unlink
		(&desc->activity->frames[priority].inactive, desc);
	      activity_list_enqueue
		(&desc->activity->frames[priority].active, desc);

	      desc->dirty |= dirty;
	    }
	  else
	    inactive ++;
	}

      if (desc->dirty && ! desc->policy.discardable)
	ACTIVITY_STATS (desc->activity)->dirty ++;
      else
	ACTIVITY_STATS (desc->activity)->clean ++;
    }

  profile_end ((uintptr_t) &ager);
  ss_mutex_unlock (&kernel_lock);

  /* Update statistics every two seconds.  */
  if (period % FREQ == 0)
    {
      update_stats ();

      do_debug (1)
	{
	  /* Make the print atomic.  */
	  ss_mutex_lock (&kernel_lock);
	  uint64_t a = zalloc_memory + available_list_count (&available);
	  debug (0, "%"PRIdPTR": "PAGES_FMT" of "PAGES_FMT" (%d%%) free\n"
		 "  laundry: "PAGES_FMT"; "PAGES_FMT" active ("PAGES_FMT" new); "
		 PAGES_FMT" inactive ("PAGES_FMT" new), "PAGES_FMT" shared unmapped",
		 period / FREQ,
		 PAGES_PRINTF (a),
		 PAGES_PRINTF (memory_total),
		 (int) ((a * 100) / memory_total),
		 PAGES_PRINTF (laundry_list_count (&laundry)),
		 PAGES_PRINTF (active), PAGES_PRINTF (became_active),
		 PAGES_PRINTF (inactive), PAGES_PRINTF (became_inactive),
		 PAGES_PRINTF (shared_unmapped));
	  ss_mutex_unlock (&kernel_lock);
	}
    }
  period ++;
}

void
ager_run (struct timer *timer)
{
  ager ();

  timer->expire = time_data.ns_since_boot + 250 * 1000 * 1000;
  timer_register (timer);
}

static struct timer ager_timer;

void
ager_bootstrap (void)
{
  ager_timer.expire = time_data.ns_since_boot + 250 * 1000 * 1000;
  ager_timer.callback = ager_run;

  timer_register (&ager_timer);
}
