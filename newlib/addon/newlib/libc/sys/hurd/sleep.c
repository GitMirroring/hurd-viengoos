#include <unistd.h>
#ifdef USE_L4
#include <l4.h>
#endif

unsigned int
sleep (unsigned int seconds)
{
#ifdef USE_L4
  /* XXX: This should be interrupted if a signal is received.  */
  l4_sleep (l4_time_period (seconds * 1000 * 1000));
#else
#warning not ported
  assert(0);
#endif
  return 0;
}
