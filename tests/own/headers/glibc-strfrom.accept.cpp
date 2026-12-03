// #1914: on Linux, C++ predefines _GNU_SOURCE as GCC and Clang do. glibc's <features.h> then
// sets __USE_GNU, from which bits/libc-header-start.h turns on the C23 declarations, so
// <stdlib.h> declares strfromd, strfromf and strfroml, which libycxx's <cstdlib> brings into
// std. <features.h> alone keeps this test off libycxx.
// REQUIRES: linux-x86_64
// PARITY: by design: x86-64 glibc's headers exist only on x86-64 Linux hosts
// FLAGS: --target=x86_64-pc-linux-gnu
// XFAIL: gcc GCC selects its target without --target
#include <features.h>

#if _GNU_SOURCE != 1
#error _GNU_SOURCE is not predefined to 1
#endif
#ifndef __USE_GNU
#error glibc did not turn on its GNU declarations
#endif
