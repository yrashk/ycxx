// N3096 6.5.2.2p2. The product is one argument and the fourth argument is excess.
#include "dispatch.h"
int extra(const struct Dispatch *table, unsigned long width) {
    return table->visit(table->context, sizeof(Sample), width * width, 7UL);
}
//! error[ycxx]@4:72
//! error[gcc]@4:12
//! error[clang]@4:72
