// N3096 6.7.10. The explicit bound leaves no slot for the second callback.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(int n) {
    Action steps[1] = {raise_by_five, lower_by_nine};
    return steps[0](n);
}
//! error@5:39
