/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "user.h"

// returning from a handler takes this route back to the interrupted code
static void
p9_sigtramp(void)
{
  sigreturn();
  exit();
}

void (*
signal(int sig, void (*handler)(int)))(int)
{
  return (void (*)(int))(long)sigaction(sig, handler, p9_sigtramp);
}
