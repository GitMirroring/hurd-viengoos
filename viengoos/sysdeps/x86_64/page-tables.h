/* page-tables.h - Page table structures and accessors for x86-64.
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

#ifndef X86_64_PAGE_TABLES_H
#define X86_64_PAGE_TABLES_H	1

#include <stdint.h>
#include <stdbool.h>
#include <inttypes.h>
#include <assert.h>

#include "vm.h"

struct pte
{
  union
  {
    struct
    {
      /* Whether this entry is valid.  */
      uint64_t present: 1;
      /* Whether pages accessed via this entry are writable.  */
      uint64_t writable: 1;
      /* Whether the user may access pages via this entry.  */
      uint64_t user_accessible : 1;
      /* Whether a writethough cache policy should be used or a
	 writeback.  */
      uint64_t writethrough: 1;
      /* Whether to disable caching of the designated table/page.  */
      uint64_t cache_disable: 1;
      /* Whether the designated page has been accessed.  */
      uint64_t accessed: 1;
      /* Whether the designated page has been written to.  */
      uint64_t dirty: 1;
      /* Whether this entry is the lowest level of the page translation
	 hierarchy.  Only valid for pdpes and pdes.  */
      uint64_t super_page: 1;
      /* Whether the designated page is globally mapped.  */
      uint64_t global: 1;

      /* Available.  */
      uint64_t available_1: 3;

      /* The page this entry designates.  */
      uint64_t page: 40;

      /* Available.  */
      uint64_t available_2: 11;

      uint64_t nx: 1;
    };
    uint64_t raw;
  };
};
build_assert (sizeof (struct pte) == sizeof (uint64_t));

#define PTE_VOID { { .raw = 0 } }
#define PTE_ADDRESS(pte) (((uint64_t) (pte).page) << PAGESIZE_LOG2)
#define PTE_ADDRESS_SET(ptep, addr)		\
  ({						\
    uint64_t __addr = (addr);			\
    (ptep)->page = __addr >> PAGESIZE_LOG2;	\
  })
#define PTE_ACCESS(pte)				\
  (MEM_READABLE					\
   | ((pte).writable ? MEM_WRITABLE : 0)	\
   | ((pte).nx ? 0 : MEM_EXECUTABLE))
#define PTE_ACCESS_SET(pte, access)		\
  ({						\
    assert ((access & MEM_READABLE));		\
    pte.writable = !! (access & MEM_WRITABLE);	\
    pte.nx = ! (access & MEM_EXECUTABLE);	\
  })

#define PTE_ACCESS_FMT	"%c%c%c"
#define PTE_ACCESS_PRINTF(access)		\
  ((access) & MEM_READABLE) ? 'r' : '-',	\
  ((access) & MEM_WRITABLE) ? 'w' : '-',	\
  ((access) & MEM_EXECUTABLE) ? 'x' : '-'

#define PTE_FMT					\
  "{ %"PRIxPTR":%c " PTE_ACCESS_FMT " %c%c%c %c%c %c%c }"
#define PTE_PRINTF(pte)							\
  (((uint64_t) (pte).page) << PAGESIZE_LOG2),				\
  (pte).present ? 'P' : '-',						\
  PTE_ACCESS_PRINTF ((pte).present ? PTE_ACCESS ((pte)) : 0),		\
  !(pte).present ? '-' : ((pte).user_accessible ? 'U' : 'K'),		\
  !(pte).present ? '-' : ((pte).global ? 'G' : 'L'),			\
  !(pte).present ? '-' : ((pte).super_page ? 'S' : '4'),		\
  !(pte).present ? '-' : ((pte).writethrough ? 'T' : '-'),		\
  !(pte).present ? '-' : ((pte).cache_disable ? 'D' : '-'),		\
  !(pte).present ? '-' : ((pte).accessed ? 'A' : '-'),			\
  !(pte).present ? '-' : ((pte).dirty ? 'D' : '-')


#define PTES 512
struct page_table
{
  union
  {
    struct
    {
      uint64_t __padding0: 52;
      /* The number of present entries in this page table.  This
	 overlaps with the first pte table entry's top available
	 field.  */
      uint64_t allocated: 11;

      uint64_t __padding: 1;
    };
    struct pte entry[PTES];
  };
} __attribute__ ((aligned (4096)));
build_assert (sizeof (struct page_table) == PAGESIZE);

#define PT_SET(pt, idx, pte)			\
  ({						\
    int allocated = 0;				\
    if ((idx) == 0)				\
      allocated = (pt)->allocated;		\
						\
    (pt)->entry[(idx)] = (pte);			\
						\
    if ((idx) == 0)				\
      (pt)->allocated = allocated;		\
  })


/* Return a PML4E.  */
static inline struct pte
pml4e (uint64_t address, bool user_accessible, int access)
{
  assert ((address & (PAGESIZE - 1)) == 0);

  struct pte pte = PTE_VOID;

  pte.page = address >> PAGESIZE_LOG2;

  pte.present = 1;

  pte.user_accessible = user_accessible;

  assert ((access & MEM_READABLE));
  pte.writable = !! (access & MEM_WRITABLE);
  pte.nx = ! (access & MEM_EXECUTABLE);

  return pte;
}

/* Return a PDPE.  */
static inline struct pte
pdpe (uint64_t address, bool user_accessible, int access,
      bool super_page, bool global)
{
  struct pte pte = pml4e (address, user_accessible, access);

  if (super_page)
    {
      /* Must be aligned on a 1 GB boundary.  */
      assert ((address & ((UINT64_C (1) << 30) - 1)) == 0);

      pte.super_page = 1;

      pte.global = global;
    }
  else
    assert (! global);

  return pte;
}

/* Return a PDE.  */
static inline struct pte
pde (uint64_t address, bool user_accessible, int access,
     bool super_page, bool global)
{
  struct pte pte = pml4e (address, user_accessible, access);

  if (super_page)
    {
      /* Must be aligned on a 2 MB boundary.  */
      assert ((address & ((UINT64_C (1) << 21) - 1)) == 0);

      pte.super_page = 1;

      pte.global = global;
    }
  else
    assert (! global);

  return pte;
}

/* Return a PTE.  */
static inline struct pte
pte (uint64_t address, bool user_accessible, int access, bool global)
{
  struct pte pte = pml4e (address, user_accessible, access);

  pte.global = global;

  return pte;
}

struct addr
{
  union
  {
    struct
    {
      uint64_t page_offset: 12;
      uint64_t pt_index: 9;
      uint64_t pd_index: 9;
      uint64_t pdp_index: 9;
      uint64_t pml4_index: 9;
      uint64_t sign_extension: 16;
    };

    uint64_t raw;
  };
};

build_assert (sizeof (struct addr) == sizeof (uint64_t));

#define ADDR_PAGE_OFFSET(__addr)			\
  ({							\
    struct addr ___addr = { { .raw = (__addr) } };	\
    ___addr.page_offset;				\
  })
#define ADDR_PT_INDEX(__addr)				\
  ({							\
    struct addr ___addr = { { .raw = (__addr) } };	\
    ___addr.pt_index;					\
  })
#define ADDR_PD_INDEX(__addr)				\
  ({							\
    struct addr ___addr = { { .raw = (__addr) } };	\
    ___addr.pd_index;					\
  })
#define ADDR_PDP_INDEX(__addr)				\
  ({							\
    struct addr ___addr = { { .raw = (__addr) } };	\
    ___addr.pdp_index;					\
  })
#define ADDR_PML4_INDEX(__addr)				\
  ({							\
    struct addr ___addr = { { .raw = (__addr) } };	\
    ___addr.pml4_index;					\
  })

#define pte_shootdown(addr)				\
  ({							\
    uint64_t __addr = (addr);				\
    asm volatile ("invlpg (%0)" :: "r" (__addr));	\
  })

#endif  /* X86_64_PAGE_TABLES_H */
