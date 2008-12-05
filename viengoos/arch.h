/* arch.h - Architecture specific functions.
   Copyright (C) 2003 Free Software Foundation, Inc.
   Written by Tom Bachmann.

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

#ifndef RM_ARCH_H
#define RM_ARCH_H RM_ARCH_H
#include <stdint.h>

/* reset the machine */
void arch_reset (void);

/* halt the machine */
void arch_halt (void);

/* sleep for N usecs */
void arch_sleep (uint64_t n);

/* Do general bootstrap. Called from main immediately after parsing
   arguments and initializing output */
void arch_bootstrap (void);

#endif
