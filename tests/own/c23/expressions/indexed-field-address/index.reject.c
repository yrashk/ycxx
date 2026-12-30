// N3096 6.5.2.1 and 6.5.3.2. Address formation still requires an integer subscript.
#include "api.h"
int change(unsigned short *);
int bad(struct Grid *p, int *index) {
    return change(&p->codes[1][index]);
}
//! error[ycxx]@5:32
//! error[gcc]@5:31
//! error[clang]@5:31
