/* bits/sys.h - System definitions, x86-64 version.
   Copyright (C) 2009 Free Software Foundation, Inc.
   Written by Neal H. Walfield <neal@gnu.org>.

   This file is part of the GNU Hurd.

   GNU Hurd is free software: you can redistribute it and/or modify it
   under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   GNU Hurd is distributed in the hope that it will be useful, but
   WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with GNU Hurd.  If not, see
   <http://www.gnu.org/licenses/>.  */

#ifndef _VIENGOOS_BITS_SYS_H
#define _VIENGOOS_BITS_SYS_H 1

/* The number of ticks since boot (updated by the architecture
   dependency code).  */
struct vg_time
{
  union
  {
    struct
    {
      /* The number of nanoseconds since boot.  */
      uint64_t ns_since_boot;
      /* The clocks frequency in Hz.  */
      uint64_t frequency;
    };
    char raw[PAGESIZE];
  };
};

/* The location of the time page.  */
#define VG_TIME \
  ((volatile struct vg_time *) ((UINT64_C (1) << 47) - PAGESIZE))

#endif
