/* timer.h - Timer interface for the IA-32 Architecture.
   Copyright (C) 2006 Marcus Brinkmann  <marcus@gnu.org>

   This file is part of the GNU Hird.

   The GNU Hird is free software; you can redistribute it and/or
   modify it under the terms of the GNU General Public License as
   published by the Free Software Foundation; either version 3, or (at
   your option) any later version.

   The GNU Hird is distributed in the hope that it will be useful, but
   WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software
   Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111, USA. */

#ifndef TIMER_H
#define TIMER_H	1

/* Set up the TIMER.  This is part of the boot code.  */
void setup_timer (void);

#endif	/* ! TIMER_H */
