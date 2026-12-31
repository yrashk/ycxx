// N3220 6.2.7 and 6.7.3.4. Clang compatibility keeps the first layout in either order.
// FLAGS: -fcompat=clang -pedantic-errors
// XFAIL: gcc #4405 GCC diagnoses the conflicting nested tags.
// PEER: observer.cpp
// EXIT: 0
#include "first.h"
struct Envelope { int lead; struct Detailed data; int tail; };
struct Archive { int lead; struct Brief data; int tail; };
#include "access.h"
