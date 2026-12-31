// N3096 6.3.2.1, 6.5.2.3 and 6.5.16.1. Grouping preserves const elements.
#include "api.h"
void bad(const struct Canvas *canvas) {
    mark((canvas->pixels[2]));
}
//! error[ycxx]@4:10
//! error[gcc]@4:25
//! error[clang]@4:10
