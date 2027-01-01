// N3096 6.7.2.1p22. The named structure contributes w, not its child k.
#include "view.h"
long read(const struct View *p)
{
    return p->k;
}
//! error[gcc]@5:13
//! error[clang]@5:15
//! error[ycxx]@5:15
