// N3096 6.3.2.3 and 6.5.16.1. Conversion to void * cannot drop const.
#include "api.h"
void bad(const struct Canvas *canvas) {
    paint(canvas->pixels[0], 0, 0);
}
//! error[ycxx]@4:11
//! error[gcc]@4:25
//! error[clang]@4:11
