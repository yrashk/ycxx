// N3096 6.7.10 and 6.5.16.1. A later element still needs the declared signature.
// FLAGS: -pedantic-errors
#include "api.h"
int combine(int, int);
int bad(int n) {
    Action steps[] = {raise_by_five, combine};
    return steps[0](n);
}
//! error@6:38
