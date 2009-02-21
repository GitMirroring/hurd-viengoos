/* timer.c - Timer code for the x86_64.
   Copyright (C) 2007 Marcus Brinkmann  <marcus@gnu.org>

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

/* FIXME: This should somehow be moved to platform, as it is basically
          the same as on ia32. */

#if HAVE_CONFIG_H
#include <config.h>
#endif

#include <stdint.h>
#include <sys/io.h>

#include "arch.h"
#include "debug.h"
#include "x86-64.h"
#include "pic.h"
#include "scheduler.h"
#include "timer-arch.h"
#include "timer.h"
#include "bottom-half.h"


/* The base address of the RTC.  The I/O ports used are at the base
   address and the one following it.  */
#define RTC_BASE		(0x70)

/* The registers of the RTC.  A register is selected by writing the
   register number to the base address and then manipulating the one
   following it.  */
#define RTC_SECONDS		(0x00)
#define RTC_SECONDS_ALARM	(0x01)
#define RTC_MINUTES		(0x02)
#define RTC_MINUTES_ALARM	(0x03)
#define RTC_HOURS		(0x04)
#define RTC_HOURS_ALARM		(0x05)
#define RTC_DAY_OF_WEEK		(0x06)
#define RTC_DATE_OF_MONTH	(0x07)
#define RTC_MONTH		(0x08)
#define RTC_YEAR		(0x09)
#define RTC_CONFIG_A		(0x0a)
#define RTC_CONFIG_B		(0x0b)
#define RTC_CONFIG_C		(0x0c)
#define RTC_CONFIG_D		(0x0d)

/* The configuration A register has four flags in the high nibble.
   The low nibble contains 15 minus the exponent for the divisor.
   That means the total rate is 2Hz * 2^(15-low nibble).  */
#define RTC_FLAG_A_UPDATE	(0x80)
#define RTC_FLAG_A_MASK		(0xf0)
#define RTC_FLAG_A_RATE		(0x0f)
#define RTC_RATE_65536HZ	(0x00)
#define RTC_RATE_32768HZ	(0x01)
#define RTC_RATE_16384HZ	(0x02)
#define RTC_RATE_8192HZ		(0x03)
#define RTC_RATE_4096HZ		(0x04)
#define RTC_RATE_2048HZ		(0x05)
#define RTC_RATE_1024HZ		(0x06)
#define RTC_RATE_512HZ		(0x07)
#define RTC_RATE_256HZ		(0x08)
#define RTC_RATE_128HZ		(0x09)
#define RTC_RATE_64HZ		(0x0a)
#define RTC_RATE_32HZ		(0x0b)
#define RTC_RATE_16HZ		(0x0c)
#define RTC_RATE_8HZ		(0x0d)
#define RTC_RATE_4HZ		(0x0e)
#define RTC_RATE_2HZ		(0x0f)

/* The flags for configuration B register.  */
#define RTC_FLAG_B_PERIODIC_INT_ENABLE	(0x40)


static uint8_t
rtc_read (uint8_t reg)
{
  /* Select the register to read.  */
  outb (reg, RTC_BASE);

  /* Read out the register.  */
  return inb (RTC_BASE + 1);
}


static void
rtc_write (uint8_t value, uint8_t reg)
{
  /* Select the register to read.  */
  outb (reg, RTC_BASE);

  /* Read out the register.  */
  outb (value, RTC_BASE + 1);
}


/* Wait for a new second to start.  This is boot code.  */
static void
wait_for_second_tick (void)
{
  uint32_t second;

  while (rtc_read (RTC_CONFIG_A) & RTC_FLAG_A_UPDATE)
    /* Busy wait while update in progress.  */;

  second = rtc_read (RTC_SECONDS);

  while (rtc_read (RTC_SECONDS) == second)
    /* Busy wait until new second starts.  */;
}


/* Sample CPU frequency.  This is boot code.  */
static uint32_t
sample_cpu_frequency (void)
{
  uint64_t tsc;

  debug (1, "Calibrating processor speed... ");

  wait_for_second_tick ();
  tsc = x86_64_rdtsc ();
  wait_for_second_tick ();

  tsc = x86_64_rdtsc () - tsc;

  do_debug (1)
    printf ("%i MHz\n", (uint32_t) (tsc / 1000000));

  return tsc / 1000;
}


/* The maximum number of miliseconds representable by ticks.  */
static uint64_t ms_max;

/* The alarm timeout counter.  */
static uint64_t ticks_alarm;

/* The tick count when we last checked the alarm.  */
static uint64_t ticks_stamp;

/* Set an alarm for the system timer.  */
void
arch_timer_alarm (uint64_t ticks)
{
  if (ticks == 0)
    {
      ticks_alarm = 0;
      return;
    }

  /* Begin a new interval.  */
  ticks_stamp = x86_64_rdtsc ();

  /* Calculate the number of ticks.  */
  ticks_alarm = ticks;
}

#define RTC_RATE RTC_RATE_64HZ
#define HZ 64

#define NS_PER_TICK (1000 * 1000 * 1000 / HZ)

/* The interrupt timer handler.  */
void
timer_interrupt (int irq)
{
  /* Acknowledge IRQ on the PIC.  */
  irq_ack (INT_IRQ8);

  /* Reset all interrupts on the RTC.  FIXME: Do we need to check if
     there really was a timer interrupt?  */
  rtc_read (RTC_CONFIG_C);

  if (ticks_alarm)
    {
      uint64_t now = x86_64_rdtsc ();
      uint64_t delta = now - ticks_stamp;

      /* Should work even on overflow.  */
      if (delta >= ticks_alarm)
	{
	  ticks_alarm = 0;
	  panic ("timer ALARM");
	  //alarm ();
	}
      else
	{
	  ticks_alarm -= delta;
	  ticks_stamp = now;
	}
    }

  time_data.ns_since_boot += NS_PER_TICK;

  timer_check ();
}

static void
setup_timer_handler (void)
{
  uint8_t flags;

  /* First register the IRQ.  */
  if (!irq_register (INT_IRQ8, timer_interrupt))
    panic ("Can not install timer interrupt handler on IRQ 8\n");

  while (rtc_read (RTC_CONFIG_A) & RTC_FLAG_A_UPDATE)
    /* Busy wait while update in progress.  */;

  /* Set the RTC rate.  */
  flags = rtc_read (RTC_CONFIG_A) & RTC_FLAG_A_MASK;
  rtc_write (flags | RTC_RATE, RTC_CONFIG_A);

  time_data.frequency = HZ;

  /* Enable periodic interrupts.  */
  flags = rtc_read (RTC_CONFIG_B);
  rtc_write (flags | RTC_FLAG_B_PERIODIC_INT_ENABLE, RTC_CONFIG_B);

  /* Reading configuration register C clears all interrupts in the
     RTC.  */
  rtc_read (RTC_CONFIG_C);

  /* Enable handling of this interrupt in the PIC.  */
  irq_unmask (INT_IRQ8);
}

uint64_t _arch_cpu_freq;

void
nanosleep (uint64_t nano_seconds)
{
  if (! _arch_cpu_freq)
    _arch_cpu_freq = sample_cpu_frequency ();

  if (nano_seconds == 0)
    return;

  uint64_t tsc = x86_64_rdtsc ();
  uint64_t delta = _arch_cpu_freq * (nano_seconds / 1000) / 1000 / 1000;
  while (x86_64_rdtsc () - tsc < delta)
    ;
}

void 
timer_arch_bootstrap (void)
{
  /* Make sure that _arch_cpu_freq is initialized.  */
  nanosleep (0);
  ms_max = UINT64_MAX / _arch_cpu_freq;

  setup_timer_handler ();
}
