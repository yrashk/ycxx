// N3096 6.7.10. An array of unknown size cannot have an empty initializer.
// FLAGS: -pedantic-errors
#include "api.h"
void build(void) {
    static struct Item items[] = {};
}
//! error[ycxx]@5:30
//! error[gcc]@5:24
//! error[clang]@5:34
