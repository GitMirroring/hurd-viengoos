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

#include <hurd/stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>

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
#define PTE_VOID { { .raw = 0 } }

build_assert (sizeof (struct pte) == sizeof (uint64_t));

#define PTES 512
struct page_table
{
  struct pte entry[PTES];
} __attribute__ ((aligned (4096)));

build_assert (sizeof (struct page_table) == PAGESIZE);

#define PTE_READABLE (1 << 0)
#define PTE_WRITABLE (1 << 1)
#define PTE_EXECUTABLE (1 << 2)
#define PTE_RW (PTE_READABLE|PTE_WRITABLE)
#define PTE_RWX (PTE_RW|PTE_EXECUTABLE)

/* Return a PML4E.  */
static inline struct pte
pml4e (uint64_t address, bool user_accessible, int access)
{
  assert ((address & (PAGESIZE - 1)) == 0);

  struct pte pte = PTE_VOID;

  pte.page = address >> PAGESIZE_LOG2;

  pte.present = 1;

  pte.user_accessible = user_accessible;

  assert ((access & PTE_READABLE));
  pte.writable = access & PTE_WRITABLE;
  pte.nx = ! (access & PTE_EXECUTABLE);

  return pte;
}

/* Return a PDPE.  */
static inline struct pte
pdpe (uint64_t address, bool user_accessible, int access, bool super_page)
{
  struct pte pte = pml4e (address, user_accessible, access);

  if (super_page)
    {
      /* Must be aligned on a 1 GB boundary.  */
      assert ((address & ((UINT64_C (1) << 30) - 1)) == 0);

      pte.super_page = 1;
    }

  return pte;
}

/* Return a PDE.  */
static inline struct pte
pde (uint64_t address, bool user_accessible, int access, bool super_page)
{
  struct pte pte = pml4e (address, user_accessible, access);

  if (super_page)
    {
      /* Must be aligned on a 2 MB boundary.  */
      assert ((address & ((UINT64_C (1) << 21) - 1)) == 0);

      pte.super_page = 1;
    }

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

#define ADDR_PAGE_OFFSET(__addr)		\
  ({						\
    struct addr addr = { { .raw = __addr } };	\
    addr.offset;				\
  })
#define ADDR_PT_INDEX(__addr)			\
  ({						\
    struct addr addr = { { .raw = __addr } };	\
    addr.pt_index;				\
  })
#define ADDR_PD_INDEX(__addr)			\
  ({						\
    struct addr addr = { { .raw = __addr } };	\
    addr.pd_index;				\
  })
#define ADDR_PDP_INDEX(__addr)			\
  ({						\
    struct addr addr = { { .raw = __addr } };	\
    addr.pdp_index;				\
  })
#define ADDR_PML4_INDEX(__addr)			\
  ({						\
    struct addr addr = { { .raw = __addr } };	\
    addr.pml4_index;				\
  })

#endif  /* X86_64_PAGE_TABLES_H */
