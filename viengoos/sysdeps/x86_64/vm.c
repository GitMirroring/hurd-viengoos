/* vm.c - Virtual memory management for x86-64.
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

/* *** WARNING ***

   DO NOT ASSIGN TO A PAGE TABLE DIRECTLY!

   Always use PT_SET!  We use some of the available bits in the page
   table entry and PT_SET will preserve those; assigning directly may
   not.

   *** WARNING ***
 */

#include <assert.h>
#include <hurd/slab.h>

#include "thread.h"
#include "zalloc.h"
#include "page-tables.h"
#include "sys.h"
#include "x86-64.h"
#include "activity.h"
#include "scheduler.h"
#include "debug.h"
#include <viengoos/bits/sys.h>
#include "timer.h"

static struct page_table pml4;
static struct page_table pdir[64];
static struct page_table pdp;

/* Memory management: page tables are allocated out of a separate pool
   of memory from objects.  */
static struct page *pool;

struct page
{
  struct page *next;
};

static void *
pool_alloc (void)
{
  struct page *page = pool;
  if (! page)
    {
      /* Do some GC.  */
      panic ("Out of memory.");
    }

  pool = page->next;

  memset (page, 0, PAGESIZE);

  return (void *) page;
}

static void
pool_free (void *page)
{
  assert (page);

  struct page *p = page;
  p->next = pool;
  pool = p;
}

static void
pool_init (void)
{
  /* Use about 4% of memory for page tables.  On a machine with 1GB of
     RAM, this translates to being able to map about 10GB of memory,
     assuming that leaf page tables are half full.  */
  int frames = memory_total / 25;

  debug (0, "Reserving %d (of %"PRId32") frames for page tables",
	 frames, memory_total);

  while (frames -- > 0)
    pool_free ((void *) zalloc (PAGESIZE));
}

/* Map descriptors are alloced from a slab.  */
static struct hurd_slab_space mapping_slab;

static error_t
mapping_slab_alloc (void *hook, size_t size, void **ptr)
{
  assert (size == PAGESIZE);

  *ptr = pool_alloc ();
  assert (*ptr);

  return 0;
}

static error_t
mapping_slab_dealloc (void *hook, void *buffer, size_t size)
{
  assert (size == PAGESIZE);

  pool_free (buffer);

  return 0;
}

static struct vm_mapping *
mapping_alloc (void)
{
  void *buffer;
  error_t err = hurd_slab_alloc (&mapping_slab, &buffer);
  if (err)
    panic ("Out of memory!");

  struct vm_mapping *mapping = buffer;
  memset (mapping, 0, sizeof (*mapping));

  return mapping;
}

static void
mapping_free (struct vm_mapping *mapping)
{
  hurd_slab_dealloc (&mapping_slab, mapping);
}

static inline void
page_table_check (struct page_table *pt, bool page_table)
{
#ifndef NDEBUG
  int i;
  int c = 0;
  for (i = 0; i < PTES; i ++)
    if (pt->entry[i].present)
      {
	c ++;

	if (page_table)
	  {
	    struct pte *pte = &pt->entry[i];
	    struct vg_object *object = phys_to_kv (PTE_ADDRESS (*pte));
	    struct object_desc *desc = object_to_object_desc (object);

	    assertx (desc->live,
		     "pte %p maps to dead object ?"VG_OID_FMT"? (memory: %p)",
		     pte, desc->oid, object);

	    struct vm_mapping *m;
	    for (m = vm_object_mappings_list_head (&desc->vm_mappings);
		 m; m = vm_object_mappings_list_next (m))
	      if (m->pte == pte)
		break;
	    assert (m);

	    struct vm_mapping *m2;
	    m2 = hurd_btree_vm_thread_mappings_find (&m->thread->vm_mappings,
						     &m->address);
	    assert (m == m2);
	  }
      }
  if (c != pt->allocated)
    for (i = 0; i < PTES; i ++)
      if (pt->entry[i].present)
	debug (5, "%d present", i);
  assertx (c == pt->allocated,
	   "%p: counted: %d; pt->allocated: %d", pt, c, pt->allocated);
#endif
}

static void
vm_as_maybe_init (struct thread *thread)
{
  if (unlikely (! thread))
    return;

  if (likely (!! thread->pml4))
    return;

  thread->pml4 = (struct page_table *) pool_alloc ();

  debug (5, OBJECT_NAME_FMT": allocating PML4 at %p",
	 OBJECT_NAME_PRINTF ((struct vg_object *) (thread)),
	 thread->pml4);

  /* Install the kernel mapping.  */
  memcpy (thread->pml4, &pml4, PAGESIZE);
}

/* The current address space.  */
static struct thread *current_as;

/* The (direct) cost of a cr3 in terms of invlpg's is 5-10 (at least
   on AMD64 processors).  There are indirect costs associated with
   reloading cr3 as opposed to invalidating individual pages, namely,
   that potentially useful translations will be flushed.  As such, we
   use the upper bound.  */
#define CR3_RELOAD_IN_INVLPGS 10
static uintptr_t shootdown_queue[CR3_RELOAD_IN_INVLPGS];
static int shootdown_queue_length;

static void
shootdown_enqueue (uintptr_t addr)
{
  assert ((addr & (PAGESIZE - 1)) == 0);
  assert (addr < KERNEL_OFFSET);

  if (shootdown_queue_length >= CR3_RELOAD_IN_INVLPGS)
    shootdown_queue_length = CR3_RELOAD_IN_INVLPGS + 1;
  else
    shootdown_queue[shootdown_queue_length ++] = addr;
}

void
vm_as_install (struct thread *thread)
{
  if (current_as == thread)
    {
      if (unlikely (shootdown_queue_length))
	{
	  if (shootdown_queue_length > CR3_RELOAD_IN_INVLPGS)
	    asm ("mov %0, %%cr3" :: "r" (current_thread->pml4));
	  else
	    {
	      int i;
	      for (i = 0; i < CR3_RELOAD_IN_INVLPGS; i ++)
		pte_shootdown (shootdown_queue[i]);
	    }

	  shootdown_queue_length = 0;
	}

      return;
    }
  shootdown_queue_length = 0;

  vm_as_maybe_init (thread);

  uintptr_t pt = kv_to_phys (unlikely (!thread || !thread->pml4)
			     ? &pml4 : thread->pml4);

  if (thread)
    debug (5, OBJECT_NAME_FMT ": installing AS (pml4: %"PRIxPTR")",
	   OBJECT_NAME_PRINTF ((struct vg_object *) thread), pt);
  else
    debug (5, "Installing bare AS (pml4: %"PRIxPTR")", pt);

  asm ("mov %0, %%cr3" :: "r" (pt));

  current_as = thread;
}

struct map
{
  struct page_table *pt;
  int idx;
};

/* Return the PTE associated with ADDR building the page table up as
   required.  ON_BEHALF_OF is only used for debugging purposes.  */
static struct map
vm_map (struct vg_object *on_behalf_of,
	struct page_table *pml4, uintptr_t addr)
{
  struct page_table *pt = pml4;
  struct pte *entry;

#define CONCAT(a, b) a##b
#define CONCAT3(a, b, c) a##b##c
#define INDEX_OR_ALLOC(LEVEL, level, ...)				\
  do {									\
    int idx = CONCAT3 (ADDR_, LEVEL, _INDEX) (addr);			\
    entry = &pt->entry[idx];						\
    if (! entry->present)						\
      {									\
	struct page_table *child = (struct page_table *) pool_alloc ();	\
	if (! child)							\
	  panic ("Out of memory.");					\
									\
	PT_SET (pt, idx,						\
		CONCAT(level, e) (kv_to_phys (child),			\
				  true, ##__VA_ARGS__));		\
	debug (5, "%d", pt->allocated);					\
	pt->allocated ++;						\
									\
	debug (5, OBJECT_NAME_FMT": allocating at " #level "[%d]: "	\
	       PTE_FMT " (%d allocated)",				\
	       OBJECT_NAME_PRINTF (on_behalf_of				\
				   ?: (struct vg_object *) root_activity), \
	       idx, PTE_PRINTF (*entry), pt->allocated);		\
									\
	page_table_check (pt, false);					\
									\
	pt = child;							\
      }									\
    else								\
      {									\
	pt = (struct page_table *) phys_to_kv (PTE_ADDRESS (*entry));	\
									\
	debug (5, OBJECT_NAME_FMT": indexing " #level "[%d]: "		\
	       PTE_FMT " (%d allocated)",				\
	       OBJECT_NAME_PRINTF (on_behalf_of				\
				   ?: (struct vg_object *) root_activity), \
	       idx, PTE_PRINTF (*entry), pt->allocated);		\
      }									\
									\
    page_table_check (pt, false);					\
  } while (0)

  page_table_check (pt, false);
  INDEX_OR_ALLOC(PML4, pml4, MEM_RWX);
  INDEX_OR_ALLOC(PDP, pdp, MEM_RWX, false, false);
  INDEX_OR_ALLOC(PD, pd, MEM_RWX, false, false);

  page_table_check (pt, true);

  int idx = ADDR_PT_INDEX (addr);
  return (struct map) { pt, idx };
}

void
vm_thread_map (struct thread *thread, struct object_desc *desc,
	       uintptr_t addr, uintptr_t access)
{
  addr &= ~(PAGESIZE - 1);

  struct vg_object *object = object_desc_to_object (desc);
  uintptr_t page = kv_to_phys (object);

  debug (5, OBJECT_NAME_FMT": mapping %"PRIxPTR" -> %"PRIxPTR,
	 OBJECT_NAME_PRINTF ((struct vg_object *) (thread)),
	 addr, page);

  assert (addr + PAGESIZE < KERNEL_OFFSET);

  vm_as_maybe_init (thread);

  struct map map = vm_map ((struct vg_object *) thread, thread->pml4, addr);
  struct page_table *pt = map.pt;
  int idx = map.idx;

  struct pte *entry = &pt->entry[idx];
  assert (entry);

  if (entry->present)
    /* There is already a page mapped here...  */
    {
      debug (5, OBJECT_NAME_FMT": pt[%d]: "PTE_FMT" (%d allocated)",
	     OBJECT_NAME_PRINTF ((struct vg_object *) (thread)),
	     idx, PTE_PRINTF (*entry), pt->allocated);

      if (PTE_ADDRESS (*entry) == page)
	/* It maps the same object...  */
	{
	  if (PTE_ACCESS (*entry) == access)
	    /* With the same access.  */
	    return;
	  else
	    {
	      struct vm_mapping *mapping;
	      mapping = hurd_btree_vm_thread_mappings_find
		(&thread->vm_mappings, (uintptr_t *) &addr);
	      assert (mapping);
	      assert (mapping->address == addr);

	      mapping->access = access;

	      debug (5, "Changing access from "
		     PTE_ACCESS_FMT " to " PTE_ACCESS_FMT,
		     PTE_ACCESS_PRINTF (PTE_ACCESS (*entry)),
		     PTE_ACCESS_PRINTF (access));

	      /* The access changed.  We can upgrade the access
		 without having to invalid the TLB entry.  Downgrading
		 requires an explicit invalidation.  */
	      if (PTE_ACCESS (*entry) & ~access)
		/* It's a downgrade.  */
		{
		  if (thread == current_as)
		    pte_shootdown (addr);
		}

	      return;
	    }
	}
      else
	/* It maps a different object.  */
	panic ("Mapping %"PRIxPTR" to %"PRIxPTR": already mapped to %"PRIxPTR,
	       addr, page, PTE_ADDRESS (*entry));
    }

  PT_SET (pt, idx, pte (page, true, access, false));
  pt->allocated ++;

  debug (5, OBJECT_NAME_FMT": pt[%d] <- "PTE_FMT" (%d allocated)",
	 OBJECT_NAME_PRINTF ((struct vg_object *) (thread)),
	 idx, PTE_PRINTF (*entry), pt->allocated);

  struct vm_mapping *mapping = mapping_alloc ();
  mapping->thread = thread;
  mapping->desc = desc;
  mapping->access = access;
  mapping->address = addr;
  mapping->pte = entry;

  struct vm_mapping *old;
  old = hurd_btree_vm_thread_mappings_insert (&thread->vm_mappings, mapping);
  assertx (! old, "Mapping %"PRIxPTR" to %p already mapped to %"PRIxPTR,
	   addr, object, old->address);
  assert (hurd_btree_vm_thread_mappings_find
	  (&thread->vm_mappings, (uintptr_t *) &addr) == mapping);


  vm_object_mappings_list_push (&desc->vm_mappings, mapping);
}

void
vm_as_destroy (struct thread *thread)
{
  if (thread == current_as)
    /* We're going to destroy the current address space.  Switch to
       another one.  */
    {
      current_as = 0;
      asm ("mov %0, %%cr3" :: "r" (kv_to_phys (&pml4)));
    }

  vm_thread_revoke (thread, 0, KERNEL_OFFSET, MEM_RWX);

  assert (thread->pml4->allocated == 1);
  struct pte *pte = &thread->pml4->entry[ADDR_PML4_INDEX (KERNEL_OFFSET)];
  assert (phys_to_kv (PTE_ADDRESS (*pte)) == &pdp);
  assert (pte->present);

  pool_free (thread->pml4);
  thread->pml4 = 0;
}

static void
update_access_dirty_bits (struct vm_mapping *mapping)
{
  struct pte *pte = mapping->pte;
  assert (pte);
  if (pte->accessed)
    {
      mapping->desc->recently_referenced = 1;
      mapping->desc->referenced = 1;
      mapping->desc->user_referenced = 1;
      pte->accessed = 0;
    }
  if (pte->dirty)
    {
      mapping->desc->recently_dirty = 1;
      mapping->desc->dirty = 1;
      mapping->desc->user_dirty = 1;
      pte->dirty = 0;
    }

}

static void
mapping_destroy (struct vm_mapping *mapping)
{
  debug (5, OBJECT_NAME_FMT": %"PRIxPTR
	 " -> "VG_OID_FMT"/%"PRIxPTR" ("PTE_ACCESS_FMT")",
	 OBJECT_NAME_PRINTF ((struct vg_object *) (mapping->thread)),
	 mapping->address, mapping->desc->oid,
	 kv_to_phys (object_desc_to_object (mapping->desc)),
	 PTE_ACCESS_PRINTF (mapping->access));

  struct thread *thread = mapping->thread;

  hurd_btree_vm_thread_mappings_detach (&thread->vm_mappings, mapping);
  vm_object_mappings_list_unlink (&mapping->desc->vm_mappings, mapping);

  struct pte *pte = mapping->pte;
  assert (pte);
  struct vg_object *object = object_desc_to_object (mapping->desc);
  assert (PTE_ADDRESS (*pte) == kv_to_phys (object));
  assert (pte->present);

  pte->present = 0;
  if (thread == current_as)
    {
      debug (5, "Shooting %p", (void *) mapping->address + 1);
      pte_shootdown (mapping->address);
    }

  /* Now that the PTE's present bit has been clear and the PTE flushed
     from the TLB, the access bits and dirty bits represent the final
     use state.  */
  update_access_dirty_bits (mapping);

  struct page_table *pt = (void *) ((uintptr_t) pte & ~(PAGESIZE - 1));
  pt->allocated --;
  page_table_check (pt, true);

  if (unlikely (pt->allocated == 0))
    /* We can deallocate the page table.  To do that we need to find
       it's parent.  This means walking the whole hierarchy.  */
    {
      struct page_table *pml4 = thread->pml4;
      page_table_check (pml4, false);
      struct pte *pml4e = &pml4->entry[ADDR_PML4_INDEX (mapping->address)];
      assert (pml4e->present);

      struct page_table *pdp = phys_to_kv (PTE_ADDRESS (*pml4e));
      page_table_check (pdp, false);
      struct pte *pdpe = &pdp->entry[ADDR_PDP_INDEX (mapping->address)];
      assert (pdpe->present);

      struct page_table *pd = phys_to_kv (PTE_ADDRESS (*pdpe));
      page_table_check (pd, false);
      struct pte *pde = &pd->entry[ADDR_PD_INDEX (mapping->address)];
      assert (pde->present);

      assert (phys_to_kv (PTE_ADDRESS (*pde)) == pt);

      pool_free (pt);
      pde->present = 0;
      if (-- pd->allocated == 0)
	/* We can free the page directory.  */
	{
	  pool_free (pd);
	  pdpe->present = 0;

	  if (-- pdp->allocated == 0)
	    /* We can free the page directory pointer.  */
	    {
	      pool_free (pdp);
	      pml4e->present = 0;
	      pml4->allocated --;

	      /* We should never remove the last entry: there is
		 always the kernel mapping.  */
	      assert (pml4->allocated > 0);
	    }
	}
    }

  mapping_free (mapping);
}

void
vm_thread_revoke (struct thread *thread,
		  uintptr_t start, uintptr_t end, uintptr_t access)
{
  debug (0, OBJECT_NAME_FMT": %"PRIxPTR" - %"PRIxPTR", "PTE_ACCESS_FMT,
	 OBJECT_NAME_PRINTF ((struct vg_object *) (thread)),
	 start, end, PTE_ACCESS_PRINTF (access));

  assert (! (access & ~MEM_RWX));
  assert (end < KERNEL_OFFSET);

  struct vm_mapping *mapping;
  if (start == 0)
    mapping = hurd_btree_vm_thread_mappings_first (&thread->vm_mappings);
  else
    {
      uintptr_t r[2];
      r[0] = start | 1;
      r[1] = end;

      mapping
	= hurd_btree_vm_thread_mappings_find_first (&thread->vm_mappings, r);
    }

  struct vm_mapping *next = mapping;
  while ((mapping = next) && mapping->address <= end)
    {
      if (mapping->address + PAGESIZE > end)
	next = NULL;
      else
	next = hurd_btree_vm_thread_mappings_next (mapping);

      assert (mapping->thread == thread);

      int clears = mapping->access & access;

      mapping->access &= ~access;
      if (! mapping->access)
	/* All access has been removed.  Free the mapping.  */
	mapping_destroy (mapping);
      else if (current_as == thread && clears)
	/* This clears some access.  */
	pte_shootdown (mapping->address);
    }
}

void
vm_object_revoke (struct object_desc *desc, uintptr_t access)
{
  assert (! (access & ~MEM_RWX));

  struct vm_mapping *mapping;
  struct vm_mapping *next;

  next = vm_object_mappings_list_head (&desc->vm_mappings);
  while ((mapping = next))
    {
      next = vm_object_mappings_list_next (mapping);

      int clears = mapping->access & access;

      mapping->access &= ~access;
      if (! mapping->access)
	/* All access has been removed.  Free the mapping.  */
	mapping_destroy (mapping);
      else if (mapping->thread == current_as && clears)
	/* This clears some access but not all.  */
	pte_shootdown (mapping->address);
      else if (! access)
	/* Save the access bits.  */
	update_access_dirty_bits (mapping);
    }
}

static void page_table_dump (int argc, char *argv[]);

static struct debug_command debug_command =
  {
    "page-tables",
    'p',
    "Print a thread's page table structures",
    page_table_dump
  };

void
vm_init (void)
{
  /* Enable global pages.  */
  x86_64_load_cr4 (X86_64_CR4_PGE, true);

  /* Enable supervisor write protect.  */
  x86_64_load_cr0 (X86_64_CR0_WP, true);

  /* Enable the execute protection bit.  */
  x86_64_load_efer (X86_64_EFER_NX, true);

  int gb_pages = 0;
  if ((cpuid (0x80000001).edx & (1 << 26)))
    {
      gb_pages = cpuid (0x80000019).ebx;
      debug (0, "Support for %d 1GB pages found.", gb_pages);
    }

  /* Set up the kernel's page tables.  */
  uint64_t gb = 1024 * 1024 * 1024;
  int j;
  uint64_t base;
  for (j = 0, base = j * gb;
       base <= kv_to_phys ((void *) last_frame)
	 && j < sizeof (pdir) / sizeof (pdir[0]);
       j ++, base = j * gb)
    {
      if (gb_pages > 0)
	{
	  PT_SET (&pdp, ADDR_PDP_INDEX ((uintptr_t) phys_to_kv (base)),
		  pdpe (kv_to_phys (&pdir[j]), false, MEM_RWX,
			true, true));
	  pdp.allocated ++;

	  gb_pages --;
	}
      else
	{
	  PT_SET (&pdp, ADDR_PDP_INDEX ((uintptr_t) phys_to_kv (base)),
		  pdpe (kv_to_phys (&pdir[j]), false, MEM_RWX,
			false, false));
	  pdp.allocated ++;

	  int i;
	  for (i = 0;
	       i < PTES && base <= kv_to_phys ((void *) last_frame);
	       i ++, base += 1 << (9 + 12))
	    {
	      extern char _text, _etext;
	      extern char _rodata, _erodata;
	      extern char stack, stack_end;

	      int access = MEM_RW;

	      uintptr_t vbase = (uintptr_t) phys_to_kv (base);
	      if ((uintptr_t) &_rodata <= vbase
		  && vbase < (uintptr_t) &_erodata)
		access = MEM_READABLE;
	      if ((uintptr_t) &_text <= vbase && vbase < (uintptr_t) &_etext)
		access = MEM_RX;
	      if ((uintptr_t) &stack <= vbase
		  && vbase < (uintptr_t) &stack_end)
		/* We need an executable stack.  */
		access = MEM_RWX;

	      PT_SET (&pdir[j], i, pde (base, false, access, true, true));
	      pdir[j].allocated ++;
	    }

	  debug (0, "i: %d, base: %"PRIxPTR", last_frame_phys: %"PRIxPTR,
		 i, base, kv_to_phys ((void *) last_frame));

	  page_table_check (&pdir[j], false);
	}
    }

  page_table_check (&pdp, false);

  PT_SET (&pml4, ADDR_PML4_INDEX (KERNEL_OFFSET),
	  pml4e (kv_to_phys (&pdp), false, MEM_RWX));
  pml4.allocated ++;

  page_table_check (&pml4, false);

  asm ("mov %0, %%cr3" :: "r" (kv_to_phys (&pml4)));

  pool_init ();

  error_t err = hurd_slab_init (&mapping_slab,
				sizeof (struct vm_mapping), 0,
				mapping_slab_alloc,
				mapping_slab_dealloc,
				NULL, NULL, NULL);
  assert (! err);

  struct map map = vm_map (NULL, &pml4, (uintptr_t) VG_TIME);

  struct pte *entry = &map.pt->entry[map.idx];
  assert (! entry->present);

  debug (0, DEBUG_BOLD ("Mapping time to %p"), VG_TIME);
  PT_SET (map.pt, map.idx, pte (kv_to_phys (&time_data),
				true, MEM_READABLE, true));

  debug_register (&debug_command);
}

void
vm_dump_from (struct page_table *pml4, uintptr_t start, uintptr_t end)
{
  struct page_table *pt = pml4;
  printf ("pml4: %p\n", pt);

  int depths[3];

  void dump (struct page_table *pt, uintptr_t addr, int depth)
  {
    if (depth == 4)
      return;

    int i;
    for (i = 0; i < PTES; i ++)
      {
	struct pte *pte = &pt->entry[i];
	if (pte->present)
	  {
	    uintptr_t a = addr + ((uintptr_t) i << (((3 - depth) * 9) + 12));
	    if (depth == 0 && i >= 256)
	      /* Make sure that the sign extension is correct.  */
	      {
		struct addr addr;
		addr.raw = a;
		addr.sign_extension = -1;
		a = addr.raw;
	      }
	    if (a > last_frame)
	      return;

	    if (start <= a && a <= end)
	      {
		int j;
		for (j = 0; j < depth; j ++)
		  printf ("[%3d]", depths[j]);
		printf ("[%3d] %16lx: " PTE_FMT,
			i, a, PTE_PRINTF (*pte));
		if (depth == 3)
		  {
		    struct object_desc *desc
		      = object_to_object_desc
		      ((struct vg_object *) phys_to_kv (PTE_ADDRESS (*pte)));

		    printf (" " VG_OID_FMT " ", VG_OID_PRINTF (desc->oid));

		    struct vm_mapping *m;
		    for (m = vm_object_mappings_list_head (&desc->vm_mappings);
			 m; m = vm_object_mappings_list_next (m))
		      if (m->pte != pte)
			printf (" " OBJECT_NAME_FMT " @ %lx;",
				OBJECT_NAME_PRINTF
				((struct vg_object *) (m->thread)),
				m->address);
		  }

		printf ("\n");
	      }

	    if (depth < 4 && ! pte->super_page)
	      {
		depths[depth] = i;
		dump (phys_to_kv (PTE_ADDRESS (*pte)), a, depth + 1);
	      }
	  }
      }
  }

  if (end == 0)
    end = -1;

  printf ("Dumping from %"PRIxPTR" - %"PRIxPTR"\n",
	  start, end);
  dump (pt, 0, 0);
}

void
vm_dump (struct thread *thread, uintptr_t start, uintptr_t end)
{
  struct page_table *pt;
  if (thread)
    pt = thread->pml4;
  else
    {
      printf ("Using cr3\n");
      uintptr_t cr3;
      asm ("movq %%cr3, %0" : "=r" (cr3));

      pt = phys_to_kv (cr3);
    }

  if (thread)
    printf (OBJECT_NAME_FMT ": ",
	    OBJECT_NAME_PRINTF ((struct vg_object *) thread));

  vm_dump_from (pt, start, end);
}

void
page_table_dump (int argc, char *argv[])
{
  struct thread *thread = current_thread;
  if (argc > 1)
    {
      char *tail = NULL;
      vg_oid_t oid = strtol (argv[1], &tail, 16);
      if (! tail || *tail != 0)
	printf ("page-tables [process [start [end]]]");

      if (oid != -1)
	{
	  struct vg_object *object
	    = object_find (root_activity, oid, -1, VG_OBJECT_POLICY_DEFAULT);
	  if (! object)
	    {
	      printf ("No such object "VG_OID_FMT"\n", oid);
	      return;
	    }

	  if (object_type (object) != vg_cap_thread)
	    {
	      printf (VG_OID_FMT " is a %s, not a thread\n",
		      oid, vg_cap_type_string (object_type (object)));
	      return;
	    }

	  thread = (struct thread *) object;
	}
    }

  uint64_t start = 0, end = UINT64_C (1) << 47;
  if (argc > 2)
    {
      char *tail = NULL;
      start = strtoul (argv[2], &tail, 16);
      if (! tail || *tail != 0)
	{
	  printf ("page-tables [process [start [end]]]");
	  return;
	}

      /* Round down.  */
      start &= ~(PAGESIZE - 1);

      /* Set end such that if no end is specified, only the specified
	 page is shown.  */
      end = start;
    }
  if (argc > 3)
    {
      char *tail = NULL;
      end = strtoul (argv[3], &tail, 16);
      if (! tail || *tail != 0)
	{
	  printf ("page-tables [process [start [end]]]");
	  return;
	}
    }

  vm_dump (thread, start, end);
}
