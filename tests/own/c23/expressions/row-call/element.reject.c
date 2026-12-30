// N3096 6.5.2.2p2 and 6.5.16.1. The row decays to short *, incompatible with int *.
#include "api.h"
void edit(int *);
void bad(struct Canvas *canvas) {
    edit(canvas->pixels[1]);
}
//! error[ycxx]@5:10
//! error[gcc]@5:24
//! error[clang]@5:10
