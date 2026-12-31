// N3096 6.5.2.1p1. Both operands would have pointer type.
#include "api.h"
void bad(struct Canvas *canvas, int *index) {
    mark(canvas->pixels[index]);
}
//! error[ycxx]@4:24
//! error[gcc]@4:24
//! error[clang]@4:24
