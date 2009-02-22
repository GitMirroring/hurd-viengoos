#include <unistd.h>
#include <viengoos/misc.h>

unsigned int
sleep (unsigned int seconds)
{
  /* Convert to nanoseconds.  */
  uint64_t ns = (uint64_t) seconds * 1000 * 1000 * 1000;

  vg_sleep (VG_ADDR_VOID, VG_ADDR_VOID, ns);

  return 0;
}
